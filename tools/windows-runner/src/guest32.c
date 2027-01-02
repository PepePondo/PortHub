// Opt-in i386 runner. Keep the normal Box64 x64 bootstrap and bridge format.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "core.h"
#include "custommem.h"
#include <time.h>
#include "debug.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "box64context.h"
#include "bridge.h"
#include "tools/bridge_private.h"
#include "regs.h"
#include "box64cpu.h"
#include "bx.h"
#include "pe32.h"
#include "dx32_layout.h"

#define STACK_SIZE (2u << 20)
static _Thread_local uint8_t *stack;
static uint8_t *main_image;
static size_t main_length;
static _Thread_local uintptr_t dx_stack;
static uintptr_t main_peb;
static size_t page;
static int translate;
static struct timespec started;
static void log_elapsed(uint32_t code)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    double ms=(now.tv_sec-started.tv_sec)*1000.0+(now.tv_nsec-started.tv_nsec)/1e6;
    fprintf(stderr,"[i386] %s exit=%u elapsed=%.3f ms\n",translate ? "dynarec" : "interpreter",code,ms);
}
extern int guest32_map_main(const char *,const uint8_t *,size_t,uint8_t *,const pe32_info *);
extern int guest32_start_tls(uint32_t *,int);
extern void guest32_end_tls(int);
extern int guest32_in_library(uintptr_t);
extern uint32_t guest32_memory(const char *,const uint32_t *);
void guest32_invalidate(uintptr_t start, size_t n, int release)
{
    cleanDBFromAddressRange(start,n,release);
    if (release) freeProtection(start,n);
}
extern void set_last_error(uint32_t);

static onebridge_t *gates;

#include "api32.inc"
#include "format32.inc"
#include "scan32.inc"
#define GATE_BYTES ((COUNT + 1 + DX32_SLOTS) * sizeof *gates)

// A callback can re-enter a shim. Preserve the interrupted interpreter's
// register state and put CREATESTRUCTW on the low guest stack when needed.
static void run_guest32(x64emu_t *emu);
static int transferring32(void);
static void transfer32(x64emu_t *emu,uint32_t frame);
static uint32_t callback32(uint32_t fn, const uint32_t *args, unsigned n,
                           const void *payload, unsigned bytes, unsigned which)
{
    x64emu_t *emu = bx_current_emu();
    uintptr_t lo = (uintptr_t)stack, sp = R_ESP;
    if (transferring32()) return 0;
    if (!fn || !stack || n>4 || sp<lo+bytes+128 || sp>lo+STACK_SIZE) return UINT32_MAX;
    unsigned char saved[offsetof(x64emu_t, context)];
    memcpy(saved,emu,sizeof saved);
    uint32_t frame[5] = {(uintptr_t)&gates[COUNT]};
    memcpy(frame+1,args,n*4);
    if (payload) {
        sp -= bytes;
        memcpy((void *)sp,payload,bytes);
        frame[which+1] = sp;
    }
    sp = ((sp - n*4) & ~(uintptr_t)15) - 4;
    memcpy((void *)sp,frame,(n+1)*4);
    R_RSP=sp;
    R_RIP=fn;
    emu->df=d_none;
    run_guest32(emu);
    uint32_t result=R_EAX;
    emu->quit=0;
    memcpy(emu,saved,sizeof saved);
    return transferring32() ? 0 : result;
}

uint32_t guest32_window_call(uint32_t fn, uint32_t hwnd, uint32_t msg,
                             uint32_t wp, uint32_t lp, const uint32_t *create)
{
    uint32_t args[]={hwnd,msg,wp,lp};
    return callback32(fn,args,4,create,create ? 48 : 0,3);
}

uint32_t guest32_notify(uint32_t fn,uint32_t base,uint32_t reason,uint32_t reserved)
{
    uint32_t args[]={base,reason,reserved};
    return callback32(fn,args,3,NULL,0,0);
}

uint32_t guest32_enum_call(uint32_t fn, const void *info, unsigned bytes, uint32_t context)
{
    uint32_t args[]={0,context};
    return callback32(fn,args,2,info,bytes,0);
}

// One default output, represented by the NULL GUID accepted by Create8.
// Keep both strings on the guest stack and allow reentrant sound calls.
uint32_t guest32_ds_enum(const char *name,const uint32_t *a)
{
    if (!a[0]) return 0x80070057u;
    static const char label[]="Primary Sound Driver";
    unsigned step=name[strlen(name)-1]=='W' ? 2 : 1;
    uint8_t text[2*(sizeof label+1)]={0};
    for (unsigned i=0;i<sizeof label;i++) text[step*i]=label[i];
    x64emu_t *emu=bx_current_emu();
    uint32_t args[]={0,0,R_ESP-step,a[1]};
    callback32(a[0],args,4,text,(sizeof label+1)*step,1);
    return 0;
}

#include "exception32.inc"
#include "fault32.inc"
#include "runtime32.inc"
#include "math32.inc"
#include "jump32.inc"
#include "frames32.inc"

uint32_t guest32_vararg(const char *op,const uint32_t *a)
{
    x64emu_t *emu=bx_current_emu();
    uintptr_t end=(uintptr_t)stack+STACK_SIZE;
    if (*op=='s') {
        uintptr_t start=R_ESP+12;
        return scan32((void *)(uintptr_t)a[0],(void *)(uintptr_t)a[1],(void *)start,(end-start)/4);
    }
    // MSVC x86 va_list is a pointer to the original argument slots.
    if (a[3]<(uintptr_t)stack || a[3]>end) return UINT32_MAX;
    return print32((void *)(uintptr_t)a[0],a[1],(void *)(uintptr_t)a[2],
                   (void *)(uintptr_t)a[3],(end-a[3])/4);
}

typedef uint64_t u;

static void invoke_impl(void *context, void *data)
{
    x64emu_t *emu = context;
    entry32 *call = data;
    uintptr_t sp = R_ESP;
    size_t bytes = (call->words + 1) * 4;
    if (sp < (uintptr_t)stack || sp > (uintptr_t)stack + STACK_SIZE - bytes) {
        fprintf(stderr, "[i386] invalid stack for %s\n", call->name);
        R_RAX = 3;
        emu->quit = 1;
        return;
    }
    uint32_t a[12] = {0};
    memcpy(a, (void *)(sp + 4), bytes - 4);

    if (!strcmp(call->name,"wvsprintfA")) {
        uintptr_t end=(uintptr_t)stack+STACK_SIZE;
        size_t words=a[2]>=(uintptr_t)stack && a[2]<=end ? (end-a[2])/4 : 0;
        R_RAX=format32((void *)(uintptr_t)a[0],(void *)(uintptr_t)a[1],
                       (void *)(uintptr_t)a[2],words);
        return;
    }
    if (call->convention==CDECL32 && !strcmp(call->name,"wsprintfA")) {
        size_t remaining=(uintptr_t)stack+STACK_SIZE-sp-bytes;
        R_RAX=format32((char *)(uintptr_t)a[0],(const char *)(uintptr_t)a[1],
                       (const uint32_t *)(sp+bytes),remaining/4);
        return;
    }
    if (!strcmp(call->name,"IsDebuggerPresent")) {
        // Report the guest PEB's BeingDebugged byte, as seen through FS.
        R_RAX=((const uint8_t *)main_peb)[2];
        return;
    }
    if (!strcmp(call->name,"CharUpperA")) { R_RAX=upper32(a[0]); return; }
    if (call->adapter == guest32_dx) {
        if (!strncmp(call->name, "Unsupported", 11)) {
            // An unknown stdcall signature cannot safely pop the caller's arguments.
            uint32_t caller;
            memcpy(&caller, (void *)sp, sizeof caller);
            fprintf(stderr, "[i386] unsupported COM method on %s, guest return %08x\n",
                    call->name[11] ? call->name + 12 : "D3D9", caller);
            fflush(stderr);
            _exit(12);
        }
        // Re-enter Box64 using this thread's original x64 stack and GS.
        // Restore all integer, SIMD, flag and segment state on return.
        unsigned char saved[offsetof(x64emu_t, context)];
        memcpy(saved, emu, sizeof saved);
        R_CS = 0x33;
        R_RSP = dx_stack;
        uint32_t hr = guest32_dx(call->name, a);
        memcpy(emu, saved, sizeof saved);
        R_RAX = hr;
        return;
    }
    if (call->adapter) { R_RAX = call->adapter(call->name, a); return; }
    if (!strcmp(call->name,"ExitProcess")) { log_elapsed(a[0]); guest32_end_tls(0); }
    u args[12],result;
    unsigned count=0;
    for (unsigned i=0;i<call->words;i++) {
        u v=a[i];
        if (call->wide_mask & (1u<<i)) {
            if (++i>=call->words) abort();
            v|=(u)a[i]<<32;
        }
        args[count++]=v;
    }
    switch (count) {
    case 0: result = ((u (*)(void))call->fn)(); break;
    case 1: result = ((u (*)(u))call->fn)(args[0]); break;
    case 2: result = ((u (*)(u,u))call->fn)(args[0],args[1]); break;
    case 3: result = ((u (*)(u,u,u))call->fn)(args[0],args[1],args[2]); break;
    case 4: result = ((u (*)(u,u,u,u))call->fn)(args[0],args[1],args[2],args[3]); break;
    case 5: result = ((u (*)(u,u,u,u,u))call->fn)(args[0],args[1],args[2],args[3],args[4]); break;
    case 6: result = ((u (*)(u,u,u,u,u,u))call->fn)(args[0],args[1],args[2],args[3],args[4],args[5]); break;
    case 7: result = ((u (*)(u,u,u,u,u,u,u))call->fn)(args[0],args[1],args[2],args[3],args[4],args[5],args[6]); break;
    default: abort();
    }
    R_RAX = (uint32_t)result;
}

static void invoke(void *context,void *data)
{
    fault_scope *s=current_scope;
    int running=s && s->running;
    if (s) s->running=0;
    invoke_impl(context,data);
    if (transferring32()) ((x64emu_t *)context)->quit=1;
    if (s) s->running=running;
}

uint32_t guest32_image(void) { return (uintptr_t)main_image; }

static int sealed;
void *guest32_low(uint32_t,size_t);
uint32_t guest32_lookup(const char *dll, const char *name)
{
    if (dll && !strcasecmp(dll,"ws2_32.dll") && name[0]=='#') {
#define WS32(id,fn,n) if (!strcmp(name,"#" #id)) name=#fn;
#include "winsock32.def"
#undef WS32
    }
    // Historical dsound ordinals share the exact same callable gates.
    if (dll && !strcasecmp(dll,"dsound.dll")) {
        if (!strcmp(name,"#1")) name="DirectSoundCreate";
        else if (!strcmp(name,"#2")) name="DirectSoundEnumerateA";
        else if (!strcmp(name,"#3")) name="DirectSoundEnumerateW";
        else if (!strcmp(name,"#11")) name="DirectSoundCreate8";
    }
    // This import is writable data, never a callable bridge.
    if (dll && !strcasecmp(dll,"msvcrt.dll") && !strcmp(name,"_adjust_fdiv")) {
        static void *flag;
        if (!flag && !sealed) flag=guest32_low(0x57000000,page);
        return (uintptr_t)flag;
    }
    if (dll && (!strcasecmp(dll, "xinput1_3.dll") || !strcasecmp(dll, "xinput9_1_0.dll")))
        dll = "xinput1_4.dll";
    for (size_t i = 0; i < COUNT; i++) {
        entry32 *call = &api[i];
        if (dll ? (!call->dll || strcasecmp(call->dll, dll)) : call->dll != NULL) continue;
        if (strcmp(call->name, name)) continue;
        if (!gates[i].CC) {
            if (sealed || call->words > 12) return 0;
            if (!call->adapter) {
                bx_import_t *im = shim_lookup(call->dll, call->target);
                if (!im || !im->fn) break;
                call->fn = im->fn;
            }
            // Keep Box64's native wrapper and data full-width. Only the
            // low address of the callable gate goes into the guest IAT.
            void *gate = bx_bridge_cb(invoke, call, call->name);
            if (!gate) return 0;
            memcpy(&gates[i], gate, sizeof *gates);
            if (call->words && call->convention==STDCALL32) {
                gates[i].C3 = 0xc2;
                gates[i].N = 4 * call->words;
            }
        }
        return (uint32_t)(uintptr_t)&gates[i];
    }
    if (!dll) abort();
    return 0;
}

extern int guest32_track_internal(void *,size_t);
extern void guest32_update_internal(void *,int);
// Share one diagnostic bridge per slot across all D3D9 interfaces.
uint32_t guest32_dx_stop(unsigned slot)
{
    return slot<DX32_SLOTS ? (uintptr_t)&gates[COUNT+1+slot] : 0;
}

static void stop_dx32(void *context,void *data)
{
    x64emu_t *emu=context;
    uintptr_t sp=R_ESP,lo=(uintptr_t)stack;
    uint32_t frame[2]={0};
    if (stack && sp>=lo && sp<=lo+STACK_SIZE-sizeof frame)
        memcpy(frame,(void *)sp,sizeof frame);
    fprintf(stderr,"[i386] unsupported COM method on %s slot %u, guest return %08x\n",
            guest32_dx_interface(frame[1]),(unsigned)(uintptr_t)data,frame[0]);
    log_elapsed(12);
    fflush(stderr);
    _exit(12);
}

#include "stops32.inc"
uint32_t guest32_gate(const char *name)
{
    return guest32_lookup(NULL, name);
}

void *guest32_low(uint32_t hint, size_t size)
{
    // No MAP_FIXED. Reject a high mapping even if the kernel accepted the hint.
    static _Atomic uint32_t cursor;
    for (unsigned i = 0; i < 8192; ++i) {
        uintptr_t addr = i ? 0x10000000u+(cursor++%8192)*0x10000u : hint;
        if (addr < 65536 || addr > 0x80000000u - size) continue;
        void *p = mmap((void *)addr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) continue;
        if ((uintptr_t)p >= 65536 && (uintptr_t)p <= 0x80000000u - size) {
            if (guest32_track_internal(p,size)) return p;
            munmap(p,size);
            return NULL;
        }
        munmap(p, size);
    }
    return NULL;
}

void guest32_unmap(void *address, size_t length)
{
    guest32_update_internal(address,0);
    munmap(address, length);
}

// The native shim creates the emulator and its own TEB before this call.
static uint32_t run32(uintptr_t entry, uint32_t argument, int child)
{
    uint8_t *teb = guest32_low(0x60000000, page);
    if (!teb) return 8;
    x64emu_t *emu = bx_current_emu();
    uint32_t *t = (uint32_t *)teb;
    uintptr_t top = (uintptr_t)stack + STACK_SIZE;
    t[0] = UINT32_MAX;
    t[1] = top;
    t[2] = (uintptr_t)stack;
    t[6] = (uintptr_t)teb;
    t[8] = getpid();
    t[9] = gettid();
    t[11] = (uintptr_t)(teb+0x100);
    t[12] = main_peb;
    dx_stack = R_RSP;
    uint16_t cs = R_CS;
    emu->segs[_FS] = 0;
    emu->segs_offs[_FS] = (uintptr_t)teb;
    R_CS = 0x23;
    R_RSP = top - (child ? 8 : 4);
    if (child) *(uint32_t *)(R_RSP + 4) = argument;
    *(uint32_t *)R_RSP = (uintptr_t)&gates[COUNT];
    R_RIP = entry;
    emu->quit = 0;
    emu->df = d_none;
    fprintf(stderr, "[i386] entering PE32 %s\n",translate ? "dynarec" : "interpreter");
    uint32_t result=3;
    if (guest32_start_tls((uint32_t *)(teb+0x100),child)) {
        run_guest32(emu);
        result=R_EAX;
        emu->quit=0;
    }
    guest32_end_tls(child ? 3 : 0);
    R_CS = cs;
    R_RSP = dx_stack;
    guest32_unmap(teb, page);
    return result;
}

int guest32_thread(uintptr_t entry, uintptr_t arg, uint32_t *code)
{
    // DXVK creates x64 guest threads in the same process.
    if (!main_image || entry>=0x80000000u || (entry - (uintptr_t)main_image >= main_length && !guest32_in_library(entry))) return 0;
    stack = guest32_low(0x50000000, STACK_SIZE);
    *code = stack ? run32(entry, arg, 1) : 8;
    if (stack) guest32_unmap(stack, STACK_SIZE);
    return 1;
}

static int enter32(uint8_t *image, const pe32_info *p, const char *path)
{
    main_peb = (uintptr_t)guest32_low(0x60000000, page);
    if (!main_peb) return 3;
    extern int guest32_init_process(const char *);
    if (!guest32_init_process(path)) return 3;
    ((uint32_t *)main_peb)[2] = (uintptr_t)image;
    ((uint32_t *)main_peb)[6] = guest32_heap("GetProcessHeap",NULL);
    memcpy(&gates[COUNT], (void *)bx_exit_bridge(), sizeof *gates);
    for (size_t i = 0; i < COUNT; ++i)
        // A missing native implementation cannot prevent unrelated starts.
        if (!guest32_lookup(api[i].dll, api[i].name) && !api[i].dll) return 3;
    for (unsigned slot=0;slot<DX32_SLOTS;slot++) {
        void *gate=bx_bridge_cb(stop_dx32,(void *)(uintptr_t)slot,"Unsupported.D3D9");
        if (!gate) return 3;
        memcpy(&gates[COUNT+1+slot],gate,sizeof *gates);
    }
    sealed=1;
    fprintf(stderr,"[i386] %u unresolved startup imports\n",missing_count);
    if (mprotect(gates, GATE_BYTES, PROT_READ)) return 3;
    const char *mode=getenv("KD_I386_INTERPRETER");
    translate=(!mode || strcmp(mode,"1")) && BOX64ENV(dynarec);
    // Both execution modes read guest instructions as data.
    guest32_update_internal(gates,32);
    bx_register_code(gates, GATE_BYTES, PROT_READ | PROT_EXEC);
    extern void kd_set_image(uint8_t *, size_t);
    kd_set_image(image, p->size);
    shim_set_image(image, p->size, 0);
    shim_thread_attach(1);
    if (getenv("KD_GAMEPAD_PRESENT")) {
        extern void kd_pad_mark_connected(void);
        kd_pad_mark_connected();
    }
    main_length = p->size;
    main_image = image;
    clock_gettime(CLOCK_MONOTONIC,&started);
    uint32_t result=run32((uintptr_t)image + p->entry, 0, 0);
    log_elapsed(result);
    return (int)result;
}

// -1 delegates an AMD64 image to the unmodified PE32+ loader.
int try_pe32(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 3;
    struct stat st;
    if (fstat(fd, &st) || st.st_size <= 0) { close(fd); return 3; }
    uint8_t *file = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (file == MAP_FAILED) return 3;
    pe32_info p;
    int kind = pe32_read(file, st.st_size, &p);
    if (kind != 1) {
        munmap(file, st.st_size);
        return kind == 0 ? -1 : 3;
    }
    page = getpagesize();
    uint8_t *image = guest32_low(p.preferred, p.size);
    stack = guest32_low(0x50000000, STACK_SIZE);
    gates = guest32_low(0x40000000, GATE_BYTES);
    if (image && (uintptr_t)image != p.preferred && !p.reloc_size)
        fprintf(stderr, "[i386] fixed image base unavailable\n");
    int ok = image && stack && gates && guest32_map_main(path,file,st.st_size,image,&p);
    munmap(file, st.st_size);
    if (!ok) { fprintf(stderr, "[i386] image rejected\n"); return 3; }
    int status = enter32(image, &p, path);
    return status == -1 ? 255 : status;
}
