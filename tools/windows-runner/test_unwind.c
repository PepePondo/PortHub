// Synthetic x64 metadata, with the guest calls and resume boundary mocked.
#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include "../unity-runner/il2cpp/src/seh.c"

static _Alignas(16) u8 exe[1024], dll[1024], context[CTXSZ];
static u64 stack[8];
static int cleanups, filters, disposition;
static jmp_buf resumed;
static u64 resumed_ip, resumed_sp, resumed_result;

static pe_image_t make_image(u8 *base, u32 handler, u32 jump)
{
    // Same function RVAs in both images. Each frame reserves eight bytes.
    rf_t entry = {0x100, 0x140, 0x180};
    memcpy(base + 0x40, &entry, sizeof entry);
    u8 unwind[] = {1 | (3 << 3), 1, 1, 0, 1, 2, 0, 0};
    memcpy(base + 0x180, unwind, sizeof unwind);
    *(u32*)(base + 0x188) = 0x200;
    *(u32*)(base + 0x18c) = 1;
    scope_t scope = {0x100, 0x120, handler, jump};
    memcpy(base + 0x190, &scope, sizeof scope);
    return (pe_image_t){.base=base, .size=1024, .pdata_rva=0x40, .pdata_size=sizeof entry};
}

u64 bx_exit_bridge(void) { return UINT64_MAX; }
const void *bx_level_parent(u64 rsp) { (void)rsp; return NULL; }
void bx_capture(void *ctx) { memcpy(ctx, context, CTXSZ); }
void bx_resume(const void *ctx)
{
    resumed_ip = RIP_(ctx);
    resumed_sp = RSP_(ctx);
    resumed_result = R(ctx, 0);
    longjmp(resumed, 1);
}

u64 bx_call_ctx(const void *parent, void *fn, int nargs, ...)
{
    assert(parent);
    va_list ap;
    va_start(ap, nargs);
    u64 arg = va_arg(ap, u64), frame = va_arg(ap, u64);
    if (nargs == 4) {
        u64 ctx = va_arg(ap, u64);
        dispctx_t *dc = (dispctx_t*)va_arg(ap, u64);
        va_end(ap);
        u8 *owner = frame == (u64)stack ? dll : exe;
        assert(dc->image_base == (u64)owner && fn == owner + 0x200);
        assert(dc->function_entry == (u64)owner + 0x40);
        return seh_c_specific_handler(arg, frame, ctx, (u64)dc);
    }
    va_end(ap);
    assert(nargs == 2);
    if (fn == dll + 0x220) {
        assert(arg == 1 && frame == (u64)stack);
        ++cleanups;
        return 0;
    }
    assert(fn == exe + 0x240 && frame == (u64)(stack + 2));
    assert(((exrec_t*)*(u64*)arg)->code == 0x1234);
    ++filters;
    return (u64)disposition;
}

int main(void)
{
    pe_image_t app = make_image(exe, 0x240, 0x130);
    pe_image_t lib = make_image(dll, 0x220, 0);
    seh_set_image(&app);
    assert(!seh_image_base((u64)dll));
    pe_image_t invalid = lib;
    invalid.pdata_size = UINT32_MAX;
    assert(seh_add_image(&invalid) < 0);
    assert(!seh_add_image(&lib));
    u64 base;
    assert(RtlLookupFunctionEntry_((u64)dll + 0x110, (u64)&base, 0) == (u64)dll + 0x40);
    assert(base == (u64)dll);
    assert(!RtlLookupFunctionEntry_((u64)dll + 0x140, (u64)&base, 0) && !base);
    assert(seh_image_base((u64)dll + 0x141) == (u64)dll);
    RIP_(context) = (u64)dll + 0x110;
    RSP_(context) = (u64)stack;
    stack[1] = (u64)exe + 0x110;
    u64 frames[2];
    assert(RtlCaptureStackBackTrace_(0, 2, (u64)frames, 0) == 2);
    assert(frames[0] == RIP_(context) && frames[1] == stack[1]);

    // Continue execution doesn't unwind. A positive filter instead requests
    // a second pass, running the DLL's finally before resuming in the EXE.
    disposition = -1;
    assert(!RaiseException_(0x1234, 0, 0, 0));
    assert(filters == 1 && !cleanups);
    disposition = 1;
    if (!setjmp(resumed)) {
        RaiseException_(0x1234, 0, 0, 0);
        abort();
    }
    assert(filters == 2 && cleanups == 1);
    assert(resumed_ip == (u64)exe + 0x130 && resumed_sp == (u64)(stack + 2));
    assert(resumed_result == 0x1234);
    seh_set_image(&app);
    assert(!seh_image_base((u64)dll));
    puts("Cross-image SEH tests passed");
    return 0;
}
