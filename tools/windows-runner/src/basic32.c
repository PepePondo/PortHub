// Guest-only Win32 helpers. Atom names and references never enter the
// device's global namespace. Numeric atoms do not consume table slots.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
extern void set_last_error(uint32_t);

typedef struct { char *text; unsigned refs; } atom32;
static atom32 atoms[0x4000];
static pthread_mutex_t atom_lock=PTHREAD_MUTEX_INITIALIZER;

static uint32_t atom_request(const char *name,const uint32_t *a)
{
    unsigned id=a[0];
    if (!strcmp(name,"GlobalAddAtomA")) {
        if (id<65536) return id<0xc000 ? id : 0;
        const char *s=(void *)(uintptr_t)id;
        if (!*s || strnlen(s,256)==256) { set_last_error(87); return 0; }
        if (*s=='#' && s[1]) {
            unsigned value=0;
            const char *p=s+1;
            while (*p>='0' && *p<='9') {
                if (value<0xc000) value=value*10+(*p-'0');
                p++;
            }
            if (!*p) return value<0xc000 ? value : 0;
        }
        atom32 *empty=NULL;
        for (unsigned i=0;i<0x4000;i++) {
            atom32 *slot=atoms+i;
            if (!slot->refs) { if (!empty) empty=slot; continue; }
            if (!strcasecmp(slot->text,s)) {
                if (slot->refs==UINT32_MAX) return 0;
                slot->refs++;
                return 0xc000+i;
            }
        }
        if (!empty || !(empty->text=strdup(s))) { set_last_error(8); return 0; }
        empty->refs=1;
        return 0xc000+(empty-atoms);
    }
    id&=65535;
    atom32 *slot=id>=0xc000 ? atoms+id-0xc000 : NULL;
    if (!id || (slot && !slot->refs)) { set_last_error(6); return 0; }
    if (!strcmp(name,"GlobalDeleteAtom")) {
        if (slot && !--slot->refs) { free(slot->text); slot->text=NULL; }
        return 0;
    }
    if (!a[1] || (int32_t)a[2]<1) return 0;
    char number[16];
    if (!slot) snprintf(number,sizeof number,"#%u",id);
    const char *src=slot ? slot->text : number;
    size_t n=strlen(src);
    if (n>=a[2]) n=a[2]-1;
    char *dst=(void *)(uintptr_t)a[1];
    memcpy(dst,src,n);
    dst[n]=0;
    return n;
}

extern uint32_t guest32_heap(const char *,const uint32_t *);

// Plain system errors and literal templates only. Never treat guest inserts
// as host varargs, or write a native pointer into the allocated-buffer slot.
static uint32_t format_message(const uint32_t *a)
{
    char *out=(void *)(uintptr_t)a[4];
    const char *s=NULL;
    unsigned flags=a[0],cap=a[5];
    if (!out) { set_last_error(87); return 0; }
    if (flags&0x100) memset(out,0,4);
    if (flags&0x400) {
        s=(void *)(uintptr_t)a[1];
        if (!s || (flags&0x1800)) { set_last_error(87); return 0; }
        if (!(flags&0x200) && strchr(s,'%')) { set_last_error(50); return 0; }
    } else if (flags&0x1000) {
        switch (a[2]) {
            case 0: s="The operation completed successfully."; break;
            case 2: s="The system cannot find the file specified."; break;
            case 3: s="The system cannot find the path specified."; break;
            case 5: s="Access is denied."; break;
            case 6: s="The handle is invalid."; break;
            case 8: s="Not enough memory resources are available to process this command."; break;
            case 87: s="The parameter is incorrect."; break;
            case 126: s="The specified module could not be found."; break;
            case 127: s="The specified procedure could not be found."; break;
        }
    }
    if (!s) { set_last_error(317); return 0; }
    size_t n=strnlen(s,65536);
    if (n>=65536 || cap>65536) { set_last_error(87); return 0; }
    if (flags&0x100) {
        uint32_t p=guest32_heap("LocalAlloc",(uint32_t[]){0,cap>n ? cap : n+1});
        if (!p) { set_last_error(8); return 0; }
        memcpy(out,&p,4);
        out=(void *)(uintptr_t)p;
    } else if (n>=cap) { set_last_error(122); return 0; }
    memcpy(out,s,n+1);
    return n;
}

uint32_t guest32_basic(const char *name,const uint32_t *a)
{
    if (!strcmp(name,"FormatMessageA")) return format_message(a);
    if (!strncmp(name,"Global",6)) {
        pthread_mutex_lock(&atom_lock);
        uint32_t result=atom_request(name,a);
        pthread_mutex_unlock(&atom_lock);
        return result;
    }
    if (!strcmp(name,"MulDiv")) {
        int64_t num=(int64_t)(int32_t)a[0]*(int32_t)a[1],den=(int32_t)a[2];
        if (!den) return UINT32_MAX;
        int64_t result=(llabs(num)+llabs(den)/2)/llabs(den);
        if (result>INT32_MAX) return UINT32_MAX;
        return (num<0)!=(den<0) ? -result : result;
    }
    char *dst=(void *)(uintptr_t)a[0];
    if (!strcmp(name,"lstrlenA")) return dst ? strlen(dst) : 0;
    const char *src=(void *)(uintptr_t)a[1];
    if (!strncmp(name,"lstrcmp",7)) {
        if (!dst || !src) return !!dst-!!src;
        int result=name[7]=='i' ? strcasecmp(dst,src) : strcmp(dst,src);
        return (result>0)-(result<0);
    }
    if (!dst || !src) return 0;
    if (!strcmp(name,"lstrcpynA")) {
        if ((int32_t)a[2]>0) {
            size_t n=strnlen(src,a[2]-1);
            memmove(dst,src,n);
            dst[n]=0;
        }
    } else {
        if (!strcmp(name,"lstrcatA")) dst+=strlen(dst);
        memmove(dst,src,strlen(src)+1);
    }
    return a[0];
}
// Standard guest controls are built in, so legacy InitCommonControls
// needs no lazy class registration. Only empty image lists are supported.
static struct { uint32_t id,width,height; } lists32[128];
static pthread_mutex_t list_lock=PTHREAD_MUTEX_INITIALIZER;
uint32_t guest32_common(const char *op,const uint32_t *a)
{
    if (!strcmp(op,"#17") || !strcmp(op,"InitCommonControls")) return 0;
    if (!strcmp(op,"OpenPrinterA")) {
        if (a[1]) *(uint32_t *)(uintptr_t)a[1]=0;
        set_last_error(1801); // no printers installed
        return 0;
    }
    if (!strcmp(op,"DocumentPropertiesA") || !strcmp(op,"ClosePrinter")) {
        set_last_error(6);
        return *op=='D' ? UINT32_MAX : 0;
    }
    static unsigned serial;
    unsigned result=0;
    pthread_mutex_lock(&list_lock);
    for (unsigned i=0;i<128;i++) {
        if (!strcmp(op,"ImageList_Create")) {
            if (lists32[i].id) continue;
            if ((int32_t)a[0]<=0 || (int32_t)a[1]<=0) break;
            lists32[i].width=a[0];
            lists32[i].height=a[1];
            result=lists32[i].id=0xb3000000u|(++serial&0xffffff);
        } else {
            if (!a[0] || lists32[i].id!=a[0]) continue;
            if (!strcmp(op,"ImageList_Destroy")) lists32[i].id=0;
            else if (a[1] && a[2]) {
                *(uint32_t *)(uintptr_t)a[1]=lists32[i].width;
                *(uint32_t *)(uintptr_t)a[2]=lists32[i].height;
            } else break;
            result=1;
        }
        break;
    }
    pthread_mutex_unlock(&list_lock);
    return result;
}
