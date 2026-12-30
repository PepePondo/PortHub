// Exercise both DXVK load orders without Windows DLLs or a Vulkan device.
#include <assert.h>
#include <stdarg.h>
#include <unistd.h>
static int present(const char *path, int mode) { (void)path; (void)mode; return 0; }
#define access present
#include "src/kd_dxvk.c"
#undef access

static uint8_t dxgi[8], d3d[8];
static int depth, attaches, fail_attach;
static u64 iid, object, output;
static const u32 rejected = 0x80004002u;

void kd_loader_enter(void) { ++depth; }
void kd_loader_leave(void) { --depth; }
void *hades_loader_proc(const char *name) { (void)name; return NULL; }
int seh_add_image(const pe_image_t *img) { (void)img; return 0; }
void shim_add_image(uint8_t *base, size_t size, u32 tls)
{ (void)base; (void)size; (void)tls; }
void shim_call_image_callbacks(uint8_t *base, u32 reason)
{ (void)base; assert(depth && reason == 1); }

int pe_load(const char *path, pe_image_t *img)
{
    assert(depth);
    if (img == &dxgi_img) {
        assert(strstr(path, "dxgi.dll"));
        img->base = dxgi;
    } else {
        assert(img == &d3d11_img && strstr(path, "d3d11.dll"));
        assert(kd_import_override("DXGI.dll", "CreateDXGIFactory1") == dxgi + 3);
        img->base = d3d;
    }
    img->entry_rva = 1;
    return 0;
}

void *pe_export(pe_image_t *img, const char *name)
{
    assert(img == &dxgi_img && dxgi_state == READY);
    if (!strcmp(name, "CreateDXGIFactory")) return dxgi + 2;
    if (!strcmp(name, "CreateDXGIFactory1")) return dxgi + 3;
    if (!strcmp(name, "CreateDXGIFactory2")) return dxgi + 4;
    return NULL;
}

u64 bx_call(void *fn, int argc, ...)
{
    if (fn == dxgi + 1 || fn == d3d + 1) {
        assert(depth && argc == 3);
        ++attaches;
        if (fn == dxgi + 1) {
            assert(!kd_import_override("dxgi.dll", "CreateDXGIFactory1"));
            assert(load_dxvk(0) != 0); // recursive request during DllMain
        }
        return !fail_attach;
    }
    assert(!depth);
    va_list ap;
    va_start(ap, argc);
    if (fn == dxgi + 4) {
        assert(argc == 3 && va_arg(ap, u64) == 1);
    } else assert(argc == 2 && (fn == dxgi + 2 || fn == dxgi + 3));
    assert(va_arg(ap, u64) == (u64)&iid && va_arg(ap, u64) == (u64)&output);
    va_end(ap);
    if (fn == dxgi + 2) return rejected;
    output = (u64)&object;
    return 0;
}

int main(void)
{
    assert(!kd_import_override("dxgi.dll", "CreateDXGIFactory1"));
    assert(factory1((u64)&iid, 0) != 0 && !attaches);
    assert(!factory1((u64)&iid, (u64)&output) && output == (u64)&object);
    assert(attaches == 1 && d3d11_state == UNLOADED);
    assert(factory((u64)&iid, (u64)&output) == rejected && !output);
    assert(!factory2(1, (u64)&iid, (u64)&output) && output == (u64)&object);
    fail_attach = 1;
    assert(load_dxvk(1) && load_dxvk(1) && attaches == 2);
    assert(!load_dxvk(0)); // DXGI remains available after a D3D failure

    dxgi_state = d3d11_state = UNLOADED;
    assert(factory1((u64)&iid, (u64)&output) != 0 && !output);
    assert(load_dxvk(1) && attaches == 3);
    dxgi_state = UNLOADED;
    fail_attach = 0;
    assert(!load_dxvk(1) && !load_dxvk(1) && !load_dxvk(0));
    assert(attaches == 5 && !depth);
    return 0;
}
