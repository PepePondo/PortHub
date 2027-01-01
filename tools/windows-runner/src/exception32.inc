// Exceptions for PE32. The caller reserves storage on the low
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

static word top_level32(const word *args)
{
    pthread_mutex_lock(&guard);
    word fn=filter;
    pthread_mutex_unlock(&guard);
    // A CRT can invoke this API directly with its own EXCEPTION_POINTERS.
    // Do not rerun vectored handlers or walk FS a second time.
    if (fn && args[0] && guest32_handler(fn,args,1)==UINT32_MAX)
        return UINT32_MAX; // EXCEPTION_CONTINUE_EXECUTION
    return 1; // EXCEPTION_EXECUTE_HANDLER, without a native error dialog
}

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

enum { NONCONTINUABLE=1, UNWINDING=2, EXIT_UNWIND=4, BAD_STACK=8, NESTED=16 };
typedef struct active_frame {
    word address;
    int unwind;
    struct active_frame *outer;
} active_frame;
static _Thread_local active_frame *active;
#ifdef SEH32_HOST
static int transferring32(void) { return 0; }
#endif

static int valid_frame(word p,word low,word high)
{
    return p>=low && p<high && high-p>=8 && !(p&3);
}

// Validate a destination before discarding any registration. A handler
// cannot nominate an arbitrary address inside the stack as a restart point.
static int reachable(word current,word target,word low,word high)
{
    for (;;) {
        if (current==UINT32_MAX) return target==UINT32_MAX;
        if (!valid_frame(current,low,high)) return 0;
        if (current==target) return 1;
        word next=*(word *)(uintptr_t)current;
        if (next<=current || next>target) return 0;
        current=next;
    }
}

static int walk_frames(exception32 *e,word *head,word low,word high,int unwind,word target)
{
    word current=*head, nested_until=0;
    if (unwind && !target) target=UINT32_MAX;
    if (unwind && !reachable(current,target,low,high)) return -1;
    while (current!=UINT32_MAX && current!=target) {
        if (!valid_frame(current,low,high)) { e->record[1]|=BAD_STACK; return -1; }
        const word *frame=(const word *)(uintptr_t)current;
        word next=frame[0];
        if (next<=current || !frame[1]) { e->record[1]|=BAD_STACK; return -1; }

        // A second exception can reach a handler which is still running.
        // Mark the nested dispatch, or skip cleanup already in progress.
        int collided=0;
        for (active_frame *f=active;f;f=f->outer) {
            if (f->address!=current) continue;
            if (unwind && f->unwind) collided=1;
            if (!unwind && !f->unwind) {
                e->record[1]|=NESTED;
                if (nested_until<current) nested_until=current;
            }
        }
        e->dispatcher=0;
        word args[]={LOW(e->record),current,LOW(e->context),LOW(&e->dispatcher)};
        active_frame call={current,unwind,active};
        active=&call;
        word disposition=collided ? 1 : guest32_handler(frame[1],args,4);
        active=call.outer;
        if (transferring32()) return -1;
        if (current==nested_until) {
            e->record[1]&=~NESTED;
            nested_until=0;
        }
        if (!unwind && disposition==0) return 1;
        if (!unwind && disposition==2) {
            if (!reachable(next,e->dispatcher,low,high) || e->dispatcher==UINT32_MAX) return -1;
            e->record[1]|=NESTED;
            if (nested_until<e->dispatcher) nested_until=e->dispatcher;
        } else if (unwind && disposition==3) {
            word restart=e->dispatcher;
            if (restart>=target || !reachable(current,restart,low,high)) return -1;
            next=*(word *)(uintptr_t)restart;
            if (next<=restart || next>target) return -1;
        } else if (disposition!=1) return -1;
        if (unwind) {
            // An inner unwind may already have released this and later frames.
            if (*head!=current) {
                if (*head<=current || *head>target || !reachable(next,*head,low,high)) return -1;
                next=*head;
            }
            *head=next;
        }
        current=next;
    }
    return unwind && current!=target ? -1 : 0;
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
    int continuable=!(e->record[1]&NONCONTINUABLE);
    for (unsigned i=0;i<n;i++) {
        if (guest32_handler(callbacks[i],args,1)==UINT32_MAX) return continuable;
        if (transferring32()) return 0;
    }
    int found=walk_frames(e,head,low,high,0,UINT32_MAX);
    if (found) return found>0 && continuable;
    return last && guest32_handler(last,args,1)==UINT32_MAX && continuable;
}

#ifndef SEH32_HOST
word guest32_handler(word fn,const word *args,unsigned count)
{
    return callback32(fn,args,count,NULL,0,0);
}

extern void fpu_fxsave32(x64emu_t *,void *);
extern void fpu_fxrstor32(x64emu_t *,void *);

static exception32 *capture32(x64emu_t *emu,word ip,word resume_sp)
{
    uintptr_t sp=R_ESP, low=(uintptr_t)stack;
    if (!stack || sp<low+sizeof(exception32)+256 || sp>low+STACK_SIZE) _exit(14);
    exception32 *e=(void *)((sp-sizeof *e)&~(uintptr_t)15);
    memset(e,0,sizeof *e);
    word *c=e->context;
    if (emu->df!=d_none) UpdateFlags(emu);
    c[0]=0x10027; // control, integer, segment selectors and FXSAVE
    c[35]=R_GS; c[36]=R_FS; c[37]=R_ES; c[38]=R_DS;
    c[39]=R_EDI; c[40]=R_ESI; c[41]=R_EBX; c[42]=R_EDX; c[43]=R_ECX;
    c[44]=R_EAX; c[45]=R_EBP; c[46]=ip; c[47]=R_CS;
    c[48]=emu->eflags.x64; c[49]=resume_sp; c[50]=emu->segs[_SS];
    _Alignas(16) unsigned char fx[512]={0};
    fpu_fxsave32(emu,fx);
    memcpy(c+51,fx,sizeof fx);
    e->record[3]=ip;
    R_RSP=(uintptr_t)e;
    return e;
}

static void restore32(x64emu_t *emu,word *c)
{
    if (c[0]&32) {
        _Alignas(16) unsigned char fx[512];
        memcpy(fx,c+51,sizeof fx);
        fpu_fxrstor32(emu,fx);
    }
    R_EDI=c[39]; R_ESI=c[40]; R_EBX=c[41]; R_EDX=c[42]; R_ECX=c[43];
    R_EAX=c[44]; R_EBP=c[45];
    emu->eflags.x64=c[48]|2;
    emu->df=d_none;
}

uint32_t guest32_exception(const char *name,const uint32_t *a)
{
    if (!strcmp(name,"UnhandledExceptionFilter")) return top_level32(a);
    int unwind=!strcmp(name,"RtlUnwind");
    if (!unwind && strcmp(name,"RaiseException")) return registration(name,a);
    x64emu_t *emu=bx_current_emu();
    uintptr_t sp=R_ESP, low=(uintptr_t)stack;
    uintptr_t bridge_ip=R_RIP;
    exception32 *e=capture32(emu,*(word *)sp,sp+20);
    word *c=e->context, *r=e->record;
    word *head=(word *)emu->segs_offs[_FS];
    int ok;
    if (unwind) {
        if (a[2]) memcpy(r,(void *)(uintptr_t)a[2],sizeof e->record);
        else r[0]=0xc0000027;
        r[1]|=UNWINDING | (a[0] ? 0 : EXIT_UNWIND);
        c[44]=a[3];
        ok=walk_frames(e,head,low,low+STACK_SIZE,1,a[0])==0;
    } else {
        r[0]=a[0]; r[1]=a[1]&1;
        r[4]=a[3] ? (a[2]>15 ? 15 : a[2]) : 0;
        if (r[4]) memcpy(r+5,(void *)(uintptr_t)a[3],r[4]*4);
        ok=dispatch_exception(e,head,low,low+STACK_SIZE);
    }
    if (transferring32()) return 0;
    if (!ok || c[49]<low+20 || c[49]>low+STACK_SIZE) {
        fprintf(stderr,"[i386] unhandled %s %08x at %08x\n",name,r[0],r[3]);
        _exit(14);
    }
    // The stdcall gate will execute ret 16 after the callback.
    restore32(emu,c);
    if (unwind && a[0] && a[0]!=UINT32_MAX) {
        // Resume after the stdcall in the scope owning the catch frame.
        R_RIP=c[46];
        R_RSP=c[49];
        transfer32(emu,a[0]);
        if (transferring32()) return 0;
        // In-scope RtlUnwind still needs the bridge's original return PC.
        R_RIP=bridge_ip;
    }
    R_RSP=c[49]-20;
    *(word *)R_RSP=c[46];
    return R_EAX;
}
#endif
