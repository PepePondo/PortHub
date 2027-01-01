// Software exceptions for PE32. The caller reserves storage on the low
// guest stack, never expose a native pointer in EXCEPTION_POINTERS.
#include <stdint.h>
#include <string.h>
#include <pthread.h>

typedef uint32_t word;
typedef struct {
    word record[20], context[179], pointers[2], dispatcher;
} exception32;

extern word guest32_handler(word fn,const word *args,unsigned count);
static pthread_mutex_t guard=PTHREAD_MUTEX_INITIALIZER;
typedef struct { word token,fn; } vector;
static vector handlers[64];
static unsigned used;
static word serial,filter;
#define LOW(p) ((word)(uintptr_t)(p))

static word registration(const char *name,const word *a)
{
    word result=0;
    pthread_mutex_lock(&guard);
    if (!strcmp(name,"SetUnhandledExceptionFilter")) {
        result=filter;
        filter=a[0];
    } else if (!strcmp(name,"AddVectoredExceptionHandler")) {
        if (used<64 && a[1]) {
            unsigned index=a[0] ? 0 : used;
            if (!index) memmove(handlers+1,handlers,used*sizeof(vector));
            if (!++serial) ++serial;
            result=serial;
            handlers[index]=(vector){result,a[1]};
            used++;
        }
    } else {
        for (unsigned i=0;i<used;i++) if (handlers[i].token==a[0]) {
            used--;
            memmove(handlers+i,handlers+i+1,(used-i)*sizeof(vector));
            result=1;
            break;
        }
    }
    pthread_mutex_unlock(&guard);
    return result;
}

static int walk_frames(exception32 *e,word *head,word low,word high,int unwind,word target)
{
    word current=*head;
    while (current!=UINT32_MAX && current!=target) {
        if (current<low || current>high-8 || (current&3)) return -1;
        const word *frame=(const word *)(uintptr_t)current;
        word next=frame[0];
        if (next<=current || !frame[1]) return -1;
        word args[]={LOW(e->record),current,LOW(e->context),LOW(&e->dispatcher)};
        word disposition=guest32_handler(frame[1],args,4);
        if (!unwind && disposition==0) return 1; // ExceptionContinueExecution
        if (disposition!=1) return -1; // nested and collided unwinds need more state
        if (unwind) *head=next;
        current=next;
    }
    return unwind && target && current!=target ? -1 : 0;
}

static int dispatch_exception(exception32 *e,word *head,word low,word high)
{
    word callbacks[64],last;
    pthread_mutex_lock(&guard);
    unsigned n=used;
    for (unsigned i=0;i<n;i++) callbacks[i]=handlers[i].fn;
    last=filter;
    pthread_mutex_unlock(&guard);
    e->pointers[0]=LOW(e->record);
    e->pointers[1]=LOW(e->context);
    word args[]={LOW(e->pointers)};
    int continuable=!(e->record[1]&1);
    for (unsigned i=0;i<n;i++)
        if (guest32_handler(callbacks[i],args,1)==UINT32_MAX) return continuable;
    int found=walk_frames(e,head,low,high,0,UINT32_MAX);
    if (found) return found>0 && continuable;
    return last && guest32_handler(last,args,1)==UINT32_MAX && continuable;
}

#ifndef SEH32_HOST
word guest32_handler(word fn,const word *args,unsigned count)
{
    return callback32(fn,args,count,NULL,0,0);
}

uint32_t guest32_exception(const char *name,const uint32_t *a)
{
    int unwind=!strcmp(name,"RtlUnwind");
    if (!unwind && strcmp(name,"RaiseException")) return registration(name,a);
    x64emu_t *emu=bx_current_emu();
    uintptr_t sp=R_ESP, low=(uintptr_t)stack;
    if (sp<low+sizeof(exception32)+256) _exit(14);
    exception32 *e=(void *)((sp-sizeof *e)&~(uintptr_t)15);
    memset(e,0,sizeof *e);
    word *c=e->context, *r=e->record;
    c[0]=0x10003; // CONTEXT_i386 | CONTROL | INTEGER
    c[39]=R_EDI; c[40]=R_ESI; c[41]=R_EBX; c[42]=R_EDX; c[43]=R_ECX;
    c[44]=R_EAX; c[45]=R_EBP; c[46]=*(word *)sp; c[47]=R_CS;
    c[48]=emu->eflags.x64; c[49]=sp+20; c[50]=emu->segs[_SS];
    word *head=(word *)emu->segs_offs[_FS];
    r[3]=c[46];
    R_RSP=(uintptr_t)e;
    int ok;
    if (unwind) {
        if (a[2]) memcpy(r,(void *)(uintptr_t)a[2],sizeof e->record);
        else r[0]=0xc0000027;
        r[1]|=a[0] ? 2 : 6;
        c[44]=a[3];
        ok=walk_frames(e,head,low,low+STACK_SIZE,1,a[0])==0;
    } else {
        r[0]=a[0]; r[1]=a[1]&1;
        r[4]=a[3] ? (a[2]>15 ? 15 : a[2]) : 0;
        if (r[4]) memcpy(r+5,(void *)(uintptr_t)a[3],r[4]*4);
        ok=dispatch_exception(e,head,low,low+STACK_SIZE);
    }
    if (!ok || c[49]<low+20 || c[49]>low+STACK_SIZE) {
        fprintf(stderr,"[i386] unhandled %s %08x at %08x\n",name,r[0],r[3]);
        _exit(14);
    }
    // The stdcall gate will execute ret 16 after the callback.
    R_RSP=c[49]-20;
    *(word *)R_RSP=c[46];
    R_EDI=c[39]; R_ESI=c[40]; R_EBX=c[41]; R_EDX=c[42]; R_ECX=c[43]; R_EBP=c[45];
    emu->eflags.x64=c[48]|2;
    emu->df=d_none;
    return c[44];
}
#endif
