// PE32 runtime startup. Keep the guest Windows version consistent with the
// runner's x64 shims, including when the caller uses the extended layout.
#include <stdint.h>
#include <string.h>
extern void set_last_error(uint32_t);

static uint32_t version_info(uint32_t address,int wide)
{
    uint32_t *out=(void *)(uintptr_t)address;
    unsigned basic=wide ? 276 : 148;
    if (!out || (*out!=basic && *out!=basic+8)) {
        set_last_error(87);
        return 0;
    }
    memset(out+1,0,*out-4);
    out[1]=10;
    out[3]=19041;
    out[4]=2; // VER_PLATFORM_WIN32_NT
    if (*out>basic) ((uint8_t *)out)[basic+6]=1; // VER_NT_WORKSTATION
    return 1;
}

#include "text32.inc"
#include "environment32.inc"
#include "ctype32.inc"
#include "settings32.inc"

#ifndef _WIN32
extern int guest32_dialog(const uint16_t *,int,const uint16_t *,int,int);
static uint32_t message32(const uint32_t *a)
{
    const char *text=a[1] ? (const char *)(uintptr_t)a[1] : "";
    const char *title=a[2] ? (const char *)(uintptr_t)a[2] : "";
    size_t n=strnlen(text,65536),k=strnlen(title,4096);
    if (n==65536 || k==4096) return text_error(87);
    uint16_t *buf=calloc(n+k+2,sizeof *buf);
    if (!buf) return text_error(8);
    int tn=decode_bytes((const uint8_t *)text,n,buf,n,1,0);
    int kn=decode_bytes((const uint8_t *)title,k,buf+n+1,k,1,0);
    int result=guest32_dialog(buf+n+1,kn,buf,tn,a[3]);
    free(buf);
    return result ? (uint32_t)result : text_error(50);
}
#endif

uint32_t guest32_startup(const char *name,const uint32_t *a)
{
#ifndef _WIN32
    if (!strcmp(name,"MessageBoxA")) return message32(a);
#endif
    if (!strncmp(name,"GetLocaleInfo",13) || !strncmp(name,"GetWindowsDirectory",19) ||
        !strncmp(name,"GetSystemDirectory",18) || !strcmp(name,"GetUserDefaultLCID") ||
        !strcmp(name,"GetThreadLocale") || !strcmp(name,"SetHandleCount") ||
        !strcmp(name,"SetErrorMode") || !strcmp(name,"GetErrorMode")) return settings32(name,a);
    if (!strncmp(name,"CompareString",13)) return compare32(a,name[13]=='W');
    if (!strncmp(name,"GetStringType",13) || !strncmp(name,"LCMapString",11))
        return map_text32(name,a);
    if (!strcmp(name,"GetACP") || !strcmp(name,"GetOEMCP")) return 65001;
    if (!strcmp(name,"IsValidCodePage")) return a[0]==65001 || a[0]==1252;
    if (!strcmp(name,"GetCPInfo")) {
        if (!a[1] || (!utf8_page(a[0]) && a[0]!=1252)) return text_error(87);
        uint32_t info[5]={utf8_page(a[0]) ? 4 : 1,'?',0,0,0};
        memcpy((void *)(uintptr_t)a[1],info,sizeof info);
        return 1;
    }
    if (!strcmp(name,"MultiByteToWideChar")) return convert32(a,0);
    if (!strcmp(name,"WideCharToMultiByte")) return convert32(a,1);
    if (!strcmp(name,"GetVersion")) return (19041u<<16)|10;
    if (!strcmp(name,"GetVersionExA")) return version_info(a[0],0);
    if (!strcmp(name,"GetVersionExW")) return version_info(a[0],1);

    // Operate on the guest LONG itself, so translated instructions and
    // imported interlocked functions synchronize on the same four bytes.
    uint32_t *p=(void *)(uintptr_t)a[0];
    if (!strcmp(name,"InterlockedIncrement")) return __atomic_add_fetch(p,1,__ATOMIC_SEQ_CST);
    if (!strcmp(name,"InterlockedDecrement")) return __atomic_sub_fetch(p,1,__ATOMIC_SEQ_CST);
    if (!strcmp(name,"InterlockedExchange")) return __atomic_exchange_n(p,a[1],__ATOMIC_SEQ_CST);
    if (!strcmp(name,"InterlockedExchangeAdd")) return __atomic_fetch_add(p,a[1],__ATOMIC_SEQ_CST);
    if (!strcmp(name,"InterlockedCompareExchange")) {
        uint32_t old=a[2];
        __atomic_compare_exchange_n(p,&old,a[1],0,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);
        return old;
    }
    return 0;
}
