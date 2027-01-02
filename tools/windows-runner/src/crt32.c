// PE32 msvcrt.dll only. Never expose bionic heap pointers or call a
// guest comparator as an ARM function. msvcr71.dll remains a guest DLL.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdio.h>
#include <time.h>
#include <pthread.h>
#ifdef _WIN32
#include <wctype.h>
#define u_isalpha iswalpha
#define u_isdigit iswdigit
#define u_ispunct iswpunct
#define u_isspace iswspace
#else
#include <unicode/uchar.h>
#endif
extern uint32_t guest32_heap(const char *,const uint32_t *);
extern uint32_t guest32_handler(uint32_t,const uint32_t *,unsigned);

static uint32_t storage32(uint32_t ptr,uint32_t bytes,int zero)
{
    uint32_t heap=guest32_heap("GetProcessHeap",NULL);
    if (ptr && !bytes) {
        guest32_heap("HeapFree",(uint32_t[]){heap,0,ptr});
        return 0;
    }
    if (!ptr)
        return guest32_heap("HeapAlloc",(uint32_t[]){heap,zero ? 8 : 0,bytes ? bytes : 1});
    return guest32_heap("HeapReAlloc",(uint32_t[]){heap,0,ptr,bytes});
}

static void swap32(uint8_t *a,uint8_t *b,unsigned size)
{
    for (unsigned i=0;i<size;i++) {
        uint8_t tmp=a[i]; a[i]=b[i]; b[i]=tmp;
    }
}

static int less32(uint32_t fn,uint8_t *a,uint8_t *b)
{
    return (int32_t)guest32_handler(fn,(uint32_t[]){(uintptr_t)a,(uintptr_t)b},2)<0;
}

// In-place heapsort keeps callback depth and auxiliary storage bounded.
static void sort32(uint8_t *base,unsigned n,unsigned w,uint32_t cmp)
{
    if (!base || !cmp || !w || n<2 || n>(UINT32_MAX-(uintptr_t)base)/w) return;
    unsigned start=n/2;
    while (n>1) {
        unsigned root=0;
        if (start) root=--start;
        else swap32(base,base+(--n)*w,w);
        while (root<n/2) {
            unsigned child=root*2+1;
            if (child+1<n && less32(cmp,base+child*w,base+(child+1)*w)) child++;
            if (!less32(cmp,base+root*w,base+child*w)) break;
            swap32(base+root*w,base+child*w,w);
            root=child;
        }
    }
}

static uint32_t convert32(char *out,const uint16_t *src,unsigned cap)
{
    // The supported C locale uses single-byte characters.
    unsigned n=0;
    while (!out || n<cap) {
        if (src[n]>255) return UINT32_MAX;
        if (out) out[n]=src[n];
        if (!src[n]) break;
        n++;
    }
    return n;
}

uint32_t guest32_crt(const char *op,const uint32_t *a)
{
    static _Thread_local uint32_t seed=1;
    if (!strcmp(op,"rand")) { seed=seed*214013u+2531011u; return seed>>16&32767; }
    if (!strcmp(op,"srand")) { seed=a[0]; return 0; }
    if (!strcmp(op,"_initterm")) {
        if (a[1]>=a[0] && (a[1]-a[0])%4==0)
            for (uint32_t p=a[0];p<a[1];p+=4) {
                uint32_t fn=*(uint32_t *)(uintptr_t)p;
                if (fn) guest32_handler(fn,(uint32_t[]){0},0);
            }
        return 0;
    }
    uint32_t arg=a[0];
    char *s=(void *)(uintptr_t)arg;
    if (!strcmp(op,"malloc") || !strcmp(op,"??2@YAPAXI@Z")) return storage32(0,arg,0);
    if (!strcmp(op,"free") || !strcmp(op,"??3@YAXPAX@Z")) return arg ? storage32(arg,0,0) : 0;
    if (!strcmp(op,"calloc")) return arg && a[1]>UINT32_MAX/arg ? 0 : storage32(0,arg*a[1],1);
    if (!strcmp(op,"realloc")) return storage32(arg,a[1],0);
    if (!strcmp(op,"_strdup")) {
        if (!s) return 0;
        size_t n=strlen(s)+1;
        uint32_t out=storage32(0,n,0);
        if (out) memcpy((void *)(uintptr_t)out,s,n);
        return out;
    }
    if (!strcmp(op,"memmove")) { memmove(s,(void *)(uintptr_t)a[1],a[2]); return arg; }
    if (!strcmp(op,"qsort")) { sort32((uint8_t *)s,a[1],a[2],a[3]); return 0; }
    if (!strcmp(op,"strchr")) return (uintptr_t)strchr(s,a[1]);
    if (!strcmp(op,"wcslen")) {
        const uint16_t *p=(void *)s;
        unsigned n=0;
        while (p[n]) n++;
        return n;
    }
    if (!strcmp(op,"wcstombs")) return convert32(s,(void *)(uintptr_t)a[1],a[2]);
    if (!strcmp(op,"_stricmp")) return strcasecmp(s,(void *)(uintptr_t)a[1]);
    if (!strcmp(op,"atoi") || !strcmp(op,"atol")) {
        long long v=strtoll(s,NULL,10);
        return v>INT32_MAX ? INT32_MAX : v<INT32_MIN ? INT32_MIN : (int32_t)v;
    }
    if (!strcmp(op,"_ultoa")) {
        char *dst=(void *)(uintptr_t)a[1],tmp[32];
        unsigned n=0,base=a[2];
        if (!dst || base<2 || base>36) return 0;
        do { tmp[n++]="0123456789abcdefghijklmnopqrstuvwxyz"[arg%base]; arg/=base; } while (arg);
        for (unsigned i=0;i<n;i++) dst[i]=tmp[n-1-i];
        dst[n]=0;
        return a[1];
    }
    if (!strcmp(op,"_strtime") || !strcmp(op,"_strdate")) {
        time_t t=time(NULL);
        struct tm local;
#ifdef _WIN32
        localtime_s(&local,&t);
#else
        localtime_r(&t,&local);
#endif
        return s && strftime(s,9,op[4]=='t' ? "%H:%M:%S" : "%m/%d/%y",&local) ? arg : 0;
    }
    if (!strcmp(op,"setlocale")) {
        static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
        static uint32_t locale;
        const char *name=(void *)(uintptr_t)a[1];
        if (arg>5 || (name && *name && strcmp(name,"C"))) return 0;
        pthread_mutex_lock(&lock);
        if (!locale) locale=storage32(0,2,0);
        if (locale) memcpy((void *)(uintptr_t)locale,"C",2);
        pthread_mutex_unlock(&lock);
        return locale;
    }
    if (!strcmp(op,"iswalpha")) return u_isalpha(arg&65535)!=0;
    if (!strcmp(op,"iswdigit")) return u_isdigit(arg&65535)!=0;
    if (!strcmp(op,"iswpunct")) return u_ispunct(arg&65535)!=0;
    if (!strcmp(op,"iswspace")) return u_isspace(arg&65535)!=0;
    if (!strcmp(op,"toupper")) return arg>127 ? arg : toupper(arg);
    if (!strcmp(op,"tolower")) return arg>127 ? arg : tolower(arg);
    if (arg>127) return 0;
    if (!strcmp(op,"isalnum")) return isalnum(arg)!=0;
    if (!strcmp(op,"isalpha")) return isalpha(arg)!=0;
    if (!strcmp(op,"isdigit")) return isdigit(arg)!=0;
    if (!strcmp(op,"isspace")) return isspace(arg)!=0;
    if (!strcmp(op,"isxdigit")) return isxdigit(arg)!=0;
    return 0;
}
