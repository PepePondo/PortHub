// Linux host test. Stand in for both loaders and use the test executable
// itself as a file known to be mapped. No driver or game files needed.
#include "src/windows_vk.h"
#include <adrenotools/driver.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { SYSTEM, CUSTOM, SILENT, MISSING, BAD_INSTANCE, NO_GPU, TOO_OLD, NO_SYSTEM };
static int scenario, opened, destroyed;
static char stock, selected;

void *__wrap_dlopen(const char *name, int flags)
{
    assert(!strcmp(name, "libvulkan.so") && flags == RTLD_NOW);
    ++opened;
    return scenario == NO_SYSTEM ? NULL : &stock;
}

void *adrenotools_open_libvulkan(int mode, int flags, const char *tmp, const char *hooks,
        const char *dir, const char *name, const char *redirect, void **mapping)
{
    assert(mode == RTLD_NOW && flags == ADRENOTOOLS_DRIVER_CUSTOM);
    assert(!tmp && !redirect && !mapping && !strcmp(hooks, "hooks"));
    assert(!strcmp(dir, "/proc/self/") && !strcmp(name, scenario == SILENT ? "status" : "exe"));
    return &selected;
}

static VkResult create(const VkInstanceCreateInfo *ci, const VkAllocationCallbacks *a, VkInstance *out)
{
    assert(!a && ci->pApplicationInfo->apiVersion == VK_API_VERSION_1_1);
    *out = (VkInstance)&selected;
    return scenario == BAD_INSTANCE ? VK_ERROR_INITIALIZATION_FAILED : VK_SUCCESS;
}
static VkResult enumerate(VkInstance instance, uint32_t *count, VkPhysicalDevice *out)
{
    assert(instance == (VkInstance)&selected && *count == 1);
    *count = scenario == NO_GPU ? 0 : 1;
    *out = (VkPhysicalDevice)&selected;
    return VK_SUCCESS;
}
static void properties(VkPhysicalDevice gpu, VkPhysicalDeviceProperties *p)
{
    assert(gpu == (VkPhysicalDevice)&selected);
    p->apiVersion = scenario == TOO_OLD ? VK_API_VERSION_1_0 : VK_API_VERSION_1_1;
}
static void destroy(VkInstance instance, const VkAllocationCallbacks *a)
{
    assert(instance == (VkInstance)&selected && !a);
    ++destroyed;
}

void *__wrap_dlsym(void *lib, const char *name)
{
    if (lib == &stock) return &stock;
    assert(lib == &selected);
    if (scenario == MISSING && !strcmp(name, "vkQueueSubmit")) return NULL;
    if (!strcmp(name, "vkCreateInstance")) return create;
    if (!strcmp(name, "vkEnumeratePhysicalDevices")) return enumerate;
    if (!strcmp(name, "vkGetPhysicalDeviceProperties")) return properties;
    if (!strcmp(name, "vkDestroyInstance")) return destroy;
    return &selected;
}

static VkPhysicalDeviceProperties driver;
static void properties2(VkPhysicalDevice gpu, VkPhysicalDeviceProperties2 *out)
{
    assert(gpu == (VkPhysicalDevice)&selected);
    out->properties = driver;
    for (VkBaseOutStructure *s = out->pNext; s; s = s->pNext) {
        if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT_CONTROLS_PROPERTIES) {
            VkPhysicalDeviceFloatControlsProperties *p = (void *)s;
            p->shaderDenormFlushToZeroFloat32 = VK_TRUE;
            p->shaderDenormFlushToZeroFloat16 = VK_TRUE;
            p->shaderSignedZeroInfNanPreserveFloat32 = VK_TRUE;
        }
        if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES)
            ((VkPhysicalDeviceVulkan12Properties *)s)->shaderDenormFlushToZeroFloat32 = VK_TRUE;
    }
}

static void test_float_controls(void)
{
    vkGetPhysicalDeviceProperties2 = properties2;
    VkPhysicalDevice gpu = (VkPhysicalDevice)&selected;
    VkPhysicalDeviceFloatControlsProperties fp = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT_CONTROLS_PROPERTIES
    };
    VkPhysicalDeviceIDProperties id = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES, .pNext = &fp
    };
    VkPhysicalDeviceProperties2 out = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &id
    };
    driver.vendorID = 0x5143;
    driver.deviceID = 0x06050002;
    driver.driverVersion = 0x802ea000;
    windows_vk_properties2(gpu, &out);
    assert(out.pNext == &id && id.pNext == &fp && !fp.shaderDenormFlushToZeroFloat32);
    assert(fp.shaderDenormFlushToZeroFloat16 && fp.shaderSignedZeroInfNanPreserveFloat32);

    VkPhysicalDeviceVulkan12Properties core = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES
    };
    out.pNext = &core;
    windows_vk_properties2(gpu, &out);
    assert(!core.shaderDenormFlushToZeroFloat32);
    // The Adreno 740 of an AYN Thor, then Mesa Turnip and another vendor.
    driver.deviceID = 0x43050a01;
    driver.driverVersion = 0x802a4035;
    windows_vk_properties2(gpu, &out);
    assert(!core.shaderDenormFlushToZeroFloat32);
    driver.driverVersion = VK_MAKE_VERSION(26, 0, 0);
    windows_vk_properties2(gpu, &out);
    assert(core.shaderDenormFlushToZeroFloat32);
    driver.driverVersion = 0x802ea000;
    out.pNext = &fp;
    driver.vendorID++;
    windows_vk_properties2(gpu, &out);
    assert(fp.shaderDenormFlushToZeroFloat32);
}

int main(void)
{
    test_float_controls();
    char tmp[] = "/tmp/porthub-vk-XXXXXX";
    assert(mkdtemp(tmp) && !chdir(tmp));
    unsetenv("PORTHUB_DRIVER_DIR");
    setenv("PORTHUB_DRIVER_HOOKS", "hooks", 1);
    setenv("PORTHUB_DRIVER_STATUS", "status", 1);
    setenv("PORTHUB_DRIVER_USED", "used", 1);
    for (scenario = SYSTEM; scenario <= NO_SYSTEM; ++scenario) {
        opened = destroyed = 0;
        unsetenv("TU_DEBUG");
        if (scenario == SYSTEM || scenario == NO_SYSTEM) unsetenv("PORTHUB_DRIVER_DIR");
        else setenv("PORTHUB_DRIVER_DIR", "/proc/self/", 1);
        setenv("PORTHUB_DRIVER_LIB", scenario == SILENT ? "status" : "exe", 1);
        assert(windows_vk_start() == (scenario != NO_SYSTEM));
        assert(opened == (scenario != CUSTOM));
        const char *turnip = getenv("TU_DEBUG");
        assert(scenario == SYSTEM || scenario == NO_SYSTEM ? !turnip : turnip && !strcmp(turnip, "sysmem"));
        assert(destroyed == (scenario == CUSTOM || scenario == SILENT || scenario == NO_GPU || scenario == TOO_OLD));
        if (scenario == NO_SYSTEM) continue;
        if (scenario != CUSTOM) {
#define CHECK(n) assert((void *)n == &stock);
            WINDOWS_VK(CHECK)
#undef CHECK
        } else assert((void *)vkCreateAndroidSurfaceKHR == &selected);
        windows_vk_used("Test GPU");
        assert((access("used", F_OK) == 0) == (scenario == CUSTOM));
        FILE *f = fopen("status", "r");
        assert(!!f == (scenario != SYSTEM && scenario != CUSTOM));
        if (f) {
            char line[256] = {0};
            assert(fread(line, 1, sizeof line - 1, f) && strstr(line, "dir=/proc/self/\nerror="));
            fclose(f);
        }
        unlink("used");
        unlink("status");
    }
    assert(!chdir("/") && !rmdir(tmp));
    puts("Windows Vulkan loader tests passed");
}
