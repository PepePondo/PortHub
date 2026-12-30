// Loads DXVK's Windows x64 d3d11.dll + dxgi.dll PE images under Box64.
// DXVK implements Direct3D 11 on Vulkan; the Vulkan entry points come from
// the Hades WSI bridge (dispatch.c + wsi.c), which maps Win32 surfaces onto
// the Android window. Games can enumerate adapters before creating a device.
#include "shim.h"
#include "game_dll.h"
#include <limits.h>
#include <unistd.h>

extern void shim_add_image(uint8_t *base, size_t size, uint32_t tls_rva);
extern void *hades_loader_proc(const char *name);

static pe_image_t dxgi_img, d3d11_img;
enum image_state { UNLOADED, LOADING, READY, FAILED };
static enum image_state dxgi_state, d3d11_state;

static int find_dll(const char *name, char *out, size_t cap)
{
    const char *dir = getenv("KD_DXVK_DIR");
    if (dir && *dir) {
        snprintf(out, cap, "%s/%s", dir, name);
        if (access(out, R_OK) == 0) return 0;
    }
    const char *dirs[] = {"dxvk", ".", NULL};
    for (int i = 0; dirs[i]; ++i) {
        snprintf(out, cap, "%s/%s", dirs[i], name);
        if (access(out, R_OK) == 0) return 0;
    }
    return -1;
}

static int attach_image(pe_image_t *img, const char *name)
{
    if (seh_add_image(img)) return -1;
    shim_add_image(img->base, img->size, img->tls_rva);
    shim_call_image_callbacks(img->base, 1 /* DLL_PROCESS_ATTACH */);
    if (img->entry_rva) {
        u32 ok = bx_call(img->base + img->entry_rva, 3, (u64)img->base, (u64)1, (u64)0);
        fprintf(stderr, "[kd] DXVK %s DllMain -> %u\n", name, ok);
        if (!ok) return -1;
    }
    return 0;
}

// Called under the recursive guest loader lock. DllMain may re-enter the
// loader. Never use an image mid-attach or repeat callbacks after failure.
static int ensure_image(pe_image_t *img, enum image_state *state, const char *name)
{
    if (*state != UNLOADED) return *state == READY ? 0 : -1;
    *state = LOADING;
    char path[PATH_MAX];
    if (find_dll(name, path, sizeof path) || pe_load(path, img) || attach_image(img, name)) {
        *state = FAILED;
        fprintf(stderr, "[kd] cannot initialize DXVK %s\n", name);
        return -1;
    }
    *state = READY;
    fprintf(stderr, "[kd] DXVK %s ready at %p\n", name, img->base);
    return 0;
}

static int load_dxvk(int need_device)
{
    kd_loader_enter();
    int rc = ensure_image(&dxgi_img, &dxgi_state, "dxgi.dll");
    if (!rc && need_device)
        rc = ensure_image(&d3d11_img, &d3d11_state, "d3d11.dll");
    kd_loader_leave();
    return rc;
}

// PE import hook: d3d11.dll's import of dxgi.dll!CreateDXGIFactory1 must point
// directly at the guest x64 export of the DXVK dxgi PE image.
void *kd_import_override(const char *dll, const char *name)
{
    if (!strcasecmp(dll, "vulkan-1.dll")) return hades_loader_proc(name);
    if (!strcasecmp(dll, "dxgi.dll") && dxgi_state == READY) {
        void *p = pe_export(&dxgi_img, name);
        if (!p) fprintf(stderr, "[kd] DXVK dxgi export missing: %s\n", name);
        return p;
    }
    return NULL;
}

// The EXE's imports are bound before its guest thread exists. Defer DXVK
// initialization until the first call and return DXVK's own COM object.
static u64 create_factory(const char *name, u64 flags, u64 iid, u64 out, int has_flags)
{
    if (!out) return 0x887a0001u; // DXGI_ERROR_INVALID_CALL
    *(u64 *)out = 0;
    if (!iid) return 0x887a0001u;
    if (load_dxvk(0)) return 0x80004005u; // E_FAIL
    void *fn = pe_export(&dxgi_img, name);
    if (!fn) return 0x80004001u; // E_NOTIMPL
    u32 hr = has_flags ? bx_call(fn, 3, flags, iid, out) : bx_call(fn, 2, iid, out);
    fprintf(stderr, "[kd] DXVK %s -> 0x%08x\n", name, hr);
    return hr;
}

static u64 factory(u64 iid, u64 out) { return create_factory("CreateDXGIFactory", 0, iid, out, 0); }
static u64 factory1(u64 iid, u64 out) { return create_factory("CreateDXGIFactory1", 0, iid, out, 0); }
static u64 factory2(u32 flags, u64 iid, u64 out) { return create_factory("CreateDXGIFactory2", flags, iid, out, 1); }

bx_import_t win_dxgi_imports[] = {
    {"dxgi.dll", "CreateDXGIFactory", (void *)factory, 0},
    {"dxgi.dll", "CreateDXGIFactory1", (void *)factory1, 0},
    {"dxgi.dll", "CreateDXGIFactory2", (void *)factory2, 0},
    {0}
};

u64 kd_dxvk_D3D11CreateDevice(u64 adapter, u64 driverType, u64 software, u64 flags,
                              u64 featureLevels, u64 numLevels, u64 sdkVersion,
                              u64 device, u64 featureLevel, u64 context)
{
    if (load_dxvk(1)) {
        if (device) *(u64 *)device = 0;
        if (context) *(u64 *)context = 0;
        if (featureLevel) *(u32 *)featureLevel = 0;
        return 0x80004005;
    }
    void *fn = pe_export(&d3d11_img, "D3D11CreateDevice");
    if (!fn) return 0x80004005;
    u64 hr = bx_call(fn, 10, adapter, driverType, software, flags, featureLevels,
                     numLevels, sdkVersion, device, featureLevel, context);
    fprintf(stderr, "[kd] DXVK D3D11CreateDevice -> 0x%08x (device=%p ctx=%p level=0x%x)\n",
            (u32)hr, device ? (void *)*(u64 *)device : NULL, context ? (void *)*(u64 *)context : NULL,
            featureLevel ? *(u32 *)featureLevel : 0);
    return hr;
}
