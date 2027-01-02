// Only expose modules with a declared i386 ABI. Handles are opaque low
// values. Do not route GetProcAddress through the x64 shim or expose host
// addresses. Code gates stay read-only once a guest starts.
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <strings.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>

extern void set_last_error(uint32_t);
extern uint32_t guest32_lookup(const char *dll, const char *name);
extern uint32_t guest32_image(void);
static const char *const libraries[] = {
    "kernel32.dll", "user32.dll", "xinput1_4.dll", "xinput1_3.dll",
    "xinput9_1_0.dll", "winmm.dll", "d3d9.dll", "dinput8.dll", "dsound.dll", "ole32.dll", "gdi32.dll", "ntdll.dll",
    "shell32.dll", "advapi32.dll", "comctl32.dll", "winspool.drv", "msvcrt.dll", "ws2_32.dll"
};
#define LIBS (sizeof libraries / sizeof libraries[0])
// Offline Winsock. This adapter never opens Android sockets or performs
// DNS queries. Report WSASYSNOTREADY rather than claim a usable network.
uint32_t guest32_winsock(const char *name,const uint32_t *a)
{
    static _Thread_local uint32_t error;
    if (!strcmp(name,"WSAStartup")) return 10091;
    if (!strcmp(name,"WSAGetLastError")) return error;
    if (!strcmp(name,"WSASetLastError")) { error=a[0]; return 0; }
    if (!strcmp(name,"htons") || !strcmp(name,"ntohs")) return __builtin_bswap16(a[0]);
    if (!strcmp(name,"htonl") || !strcmp(name,"ntohl")) return __builtin_bswap32(a[0]);
    error=10093; // WSANOTINITIALISED
    if (!strcmp(name,"WSAGetOverlappedResult")) return 0;
    if (!strcmp(name,"WSACreateEvent") || !strcmp(name,"WSACloseEvent") ||
        !strcmp(name,"WSASetEvent") || !strcmp(name,"WSAResetEvent")) return 0;
    if (!strncmp(name,"gethostby",9) || !strcmp(name,"inet_ntoa")) return 0;
    return UINT32_MAX;
}
static unsigned references[LIBS];
static pthread_mutex_t module_lock;

extern void *guest32_low(uint32_t hint, size_t bytes);
extern size_t u2w(const char *, uint16_t *, size_t);
typedef struct {
    char path[300], command[304];
    uint16_t path_w[300], command_w[304];
} process_strings;
static process_strings *strings;

// The shared x64 command line may live above 4 GiB. Keep mutable command
// buffers separate from the image name for the lifetime of this process.
int guest32_init_process(const char *exe)
{
    if (!exe || !*exe || strlen(exe) > 255) return 0;
    strings = guest32_low(0x61000000, sizeof *strings);
    if (!strings) return 0;
    snprintf(strings->path, sizeof strings->path, "C:\\Game\\%s", exe);
    for (char *p = strings->path; *p; ++p) if (*p == '/') *p = '\\';
    snprintf(strings->command, sizeof strings->command, "\"%s\"", strings->path);
    strings->path_w[u2w(strings->path, strings->path_w, 299)] = 0;
    strings->command_w[u2w(strings->command, strings->command_w, 303)] = 0;
    return 1;
}

static int find_library(const char *s)
{
    if (!s) return -1;
    const char *name = s;
    for (; *s; s++) if (*s == '/' || *s == '\\') name = s + 1;
    for (unsigned i = 0; i < LIBS; ++i) {
        if (!strcasecmp(name, libraries[i]) ||
            (strlen(name) == strlen(libraries[i]) - 4 && !strncasecmp(name, libraries[i], strlen(name))))
            return i;
    }
    return -1;
}

void guest32_imported(const char *dll)
{
    int i = find_library(dll);
    if (i >= 0) references[i] = UINT32_MAX; // static import, process lifetime
}

// Avoid full host paths, control characters and unbounded per-frame logs.
// All calls run under module_lock.
static void report_missing(const char *name, const char *reason, unsigned value)
{
    static unsigned reports;
    if (reports >= 24 || !name) return;
    ++reports;
    const char *base = name;
    for (; *name; ++name) if (*name == '/' || *name == '\\') base = name+1;
    char safe[65];
    unsigned i = 0;
    for (; i < sizeof safe-1 && base[i]; ++i) {
        unsigned char c = base[i];
        safe[i] = c >= 32 && c < 127 ? c : '?';
    }
    safe[i] = 0;
    fprintf(stderr,"[i386] %s %s (%u)\n",reason,safe,value);
}

// Dynamic probes must still return NULL, including optional feature tests.
// Keep one diagnostic per distinct DLL and export, independent of load errors.
static void missing_export(const char *dll,uint32_t symbol)
{
    static char *seen[2048];
    static unsigned used;
    char text[320];
    if (symbol<65536) snprintf(text,sizeof text,"%.120s!#%u",dll,symbol);
    else snprintf(text,sizeof text,"%.120s!%.196s",dll,(char *)(uintptr_t)symbol);
    for (char *p=text;*p;p++)
        if ((unsigned char)*p<32 || *p=='/' || *p=='\\') *p='?';
    for (unsigned i=0;i<used;i++) if (!strcmp(seen[i],text)) return;
    if (used==2048 || !(seen[used]=strdup(text))) return;
    ++used;
    fprintf(stderr,"[i386] unavailable dynamic export %s\n",text);
    if (used==2048) fprintf(stderr,"[i386] dynamic export diagnostic limit reached\n");
}

#include "libraries32.inc"
#include "resource32.inc"

// Module mappings remain resident after detach. Acquire the loader lock
// before entering GDI so DllMain may also request strings and bitmaps.
const uint8_t *guest32_resource(uint32_t h,uint32_t type,uint32_t id,uint32_t *length)
{
    enter_loader();
    image32 *m=by_handle(h ? h : guest32_image());
    const uint8_t *p=m ? resource32(m->base,m->pe.size,m->pe.resources,m->pe.resource_size,
                                  type,id,length) : NULL;
    pthread_mutex_unlock(&module_lock);
    return p;
}

static int resource_key32(uint32_t key,int wide,uint16_t *buf,const uint16_t **name,uint32_t *id)
{
    *name=NULL;
    *id=key;
    if (key<=65535) return 1;
    *id=0; // The string address is not a numeric resource ID.
    if (wide) *name=(void *)(uintptr_t)key;
    else {
        const char *str=(void *)(uintptr_t)key;
        if (strlen(str)>255) return 0;
        buf[u2w(str,buf,255)]=0;
        *name=buf;
    }
    if ((*name)[0]!='#') return 1;
    uint32_t value=0;
    for (const uint16_t *p=*name+1;*p;p++) {
        if (*p<'0' || *p>'9' || (value=value*10+*p-'0')>65535) return 0;
    }
    *name=NULL;
    *id=value;
    return 1;
}

static uint32_t resource_request32(const char *op,const uint32_t *a)
{
    // Mapped resources have module lifetime. Remember sizes without
    // trusting a caller-supplied address as a resource directory pointer.
    static struct { uint32_t module,address,size; } seen[1024];
    static unsigned count;
    if (!strcmp(op,"FreeResource")) return 0;
    int lock=!strcmp(op,"LockResource");
    uint32_t h=lock ? 0 : a[0] ? a[0] : guest32_image();
    if (!strncmp(op,"FindResource",12)) {
        image32 *m=by_handle(h);
        uint16_t buf[2][256];
        const uint16_t *names[2];
        uint32_t type,id,len;
        if (!m || !resource_key32(a[2],op[12]=='W',buf[0],names,&type) ||
            !resource_key32(a[1],op[12]=='W',buf[1],names+1,&id)) { set_last_error(87); return 0; }
        const uint8_t *p=resource_named32(m->base,m->pe.size,m->pe.resources,
            m->pe.resource_size,type,id,&len,names);
        if (!p) { set_last_error(1814); return 0; }
        for (unsigned i=0;i<count;i++) if (seen[i].address==(uintptr_t)p) return (uintptr_t)p;
        if (count==1024) { set_last_error(8); return 0; }
        seen[count].module=h;
        seen[count].address=(uintptr_t)p;
        seen[count++].size=len;
        return (uintptr_t)p;
    }
    uint32_t value=lock ? a[0] : a[1];
    for (unsigned i=0;i<count;i++)
        if (seen[i].address==value && (!h || h==seen[i].module)) return *op=='S' ? seen[i].size : value;
    set_last_error(6);
    return 0;
}

#define BASE 0x71000000u
#define STEP 0x10000u
static int builtin_index(uint32_t handle)
{
    unsigned i=(handle-BASE)/STEP;
    return i<LIBS && handle==BASE+i*STEP && references[i] ? (int)i : -1;
}

static uint32_t request(const char *op, const uint32_t *a)
{
    if (strstr(op,"Resource")) return resource_request32(op,a);
    if (!strcmp(op,"GetProcessVersion")) {
        if (a[0] && a[0]!=(uint32_t)getpid()) { set_last_error(87); return 0; }
        return used ? images[0].pe.subsystem_version : 0;
    }
    if (!strcmp(op,"DisableThreadLibraryCalls")) {
        image32 *m=by_handle(a[0]);
        if (!m || !m->pe.dll) { set_last_error(6); return 0; }
        if (m->pe.tls) { set_last_error(87); return 0; }
        m->skip_threads=1;
        return 1;
    }
    if (!strcmp(op,"GetCommandLineA")) return (uintptr_t)strings->command;
    if (!strcmp(op,"GetCommandLineW")) return (uintptr_t)strings->command_w;
    if (!strncmp(op,"GetStartupInfo",14)) {
        // No desktop, redirected handles or window flags in this runner.
        uint32_t *info = (void *)(uintptr_t)a[0];
        if (info) { memset(info,0,68); info[0] = 68; }
        return 0;
    }
    if (!strncmp(op,"GetModuleFileName",17)) {
        const char *module_path=NULL;
        char system_path[96];
        if (a[0] && a[0]!=guest32_image()) {
            image32 *m=by_handle(a[0]);
            if (m) module_path=m->path;
            else {
                int index=builtin_index(a[0]);
                if (index<0) { set_last_error(126); return 0; }
                snprintf(system_path,sizeof system_path,"C:\\Windows\\System32\\%s",libraries[index]);
                module_path=system_path;
            }
        }
        if (!a[1] || !a[2]) { set_last_error(122); return 0; }
        int wide = op[17] == 'W';
        const void *src = wide ? (void *)strings->path_w : (void *)strings->path;
        unsigned len = 0;
        uint16_t path_w[300];
        if (module_path) {
            if (wide) { len=u2w(module_path,path_w,299); src=path_w; }
            else { src=module_path; len=strlen(module_path); }
        } else if (wide) { while (strings->path_w[len]) ++len; }
        else len = strlen(strings->path);
        uint8_t *out = (void *)(uintptr_t)a[1];
        unsigned count = len < a[2] ? len : a[2] - 1, unit = wide ? 2 : 1;
        memcpy(out,src,count * unit);
        memset(out + count * unit,0,unit);
        if (len >= a[2]) { set_last_error(122); return a[2]; }
        return len;
    }
    if (!strcmp(op,"GetProcAddress") || !strcmp(op,"FreeLibrary")) {
        image32 *m=by_handle(a[0]);
        if (m) {
            if (!strcmp(op,"FreeLibrary")) {
                if (!m->refs && !m->pinned) { set_last_error(6); return 0; }
                if (m->refs && !--m->refs && !m->pinned && m->attached) {
                    // Retain mappings so no translated return address dangles.
                    m->attached=0;
                    notify_image(m,0);
                }
                return 1;
            }
            char ordinal[8];
            snprintf(ordinal,sizeof ordinal,"#%u",a[1]&65535);
            uint32_t result=resolve_export(m,a[1]<65536 ? ordinal : (char *)(uintptr_t)a[1],0);
            if (result && !attach_pending()) result=0;
            if (!result) { missing_export(m->name,a[1]); set_last_error(127); }
            return result;
        }
        int n=builtin_index(a[0]);
        if (n<0) {
            set_last_error(6);
            return 0;
        }
        if (!strcmp(op,"FreeLibrary")) {
            if (references[n] != UINT32_MAX) --references[n];
            return 1;
        }
        char ordinal[8];
        if (a[1]<65536) snprintf(ordinal,sizeof ordinal,"#%u",a[1]);
        const char *name=a[1]<65536 ? ordinal : (void *)(uintptr_t)a[1];
        uint32_t proc = guest32_lookup(libraries[n], name);
        if (!proc) {
            missing_export(libraries[n],a[1]);
            set_last_error(127);
        }
        return proc;
    }
    int load = !strncmp(op, "LoadLibrary", 11);
    if (!a[0] && !load) return guest32_image();
    char narrow[260];
    const char *name = (void *)(uintptr_t)a[0];
    if (a[0] && op[strlen(op)-1] == 'W') {
        const uint16_t *wide = (void *)(uintptr_t)a[0];
        for (unsigned i = 0; ; ++i) {
            if (i == sizeof narrow || wide[i] > 127) { set_last_error(126); return 0; }
            narrow[i] = wide[i];
            if (!wide[i]) break;
        }
        name = narrow;
    }
    // Resource-only loads
    // and alternate search policies require a real loader.
    if (!strncmp(op,"LoadLibraryEx",13) && (a[1] || a[2])) {
        report_missing(name,"unsupported LoadLibraryEx options",a[2]);
        set_last_error(87);
        return 0;
    }
    int index = find_library(name);
    if (index<0) {
        image32 *m=library(name,load);
        if (m && (load || m->pinned || m->refs)) {
            if (load) {
                ++m->refs;
                if (!attach_pending()) { --m->refs; set_last_error(1114); return 0; }
            }
            return (uintptr_t)m->base;
        }
    }
    if (index < 0 || (!load && !references[index]) ||
        (!strcmp(libraries[index],"d3d9.dll") && !getenv("KD_DXVK9_BUNDLED"))) {
        if (load) report_missing(name,index < 0 ? "unavailable module" : "missing DXVK asset",126);
        set_last_error(126);
        return 0;
    }
    if (load && references[index] != UINT32_MAX) ++references[index];
    return BASE + index * STEP;
}

uint32_t guest32_module(const char *op, const uint32_t *args)
{
    enter_loader();
    uint32_t result = request(op, args);
    pthread_mutex_unlock(&module_lock);
    return result;
}
