// Build the existing unwinder in this translation unit so the probe can
// produce engine-relative diagnostics without changing the Unity loader.
#include "../unity-runner/il2cpp/src/seh.c"

void *checked_move(void *dst, const void *src, size_t n)
{
    if (n && (!dst || !src)) {
        fprintf(stderr, "[hades] invalid guest copy, %zu bytes\n", n);
        u64 ctx[CTXSZ / 8];
        bx_capture(ctx);
        for (unsigned i = 0; i < 16; ++i) {
            uintptr_t base = seh_image_base(RIP_(ctx));
            if (!base) break;
            fprintf(stderr, "[hades] image %p +0x%llx\n", (void*)base, (unsigned long long)(RIP_(ctx) - base));
            if (!step_plain((u8 *)ctx)) break;
        }
        _Exit(16);
    }
    return n ? memmove(dst, src, n) : dst;
}
