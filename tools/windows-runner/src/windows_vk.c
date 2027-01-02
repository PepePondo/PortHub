#include "windows_vk.h"
#include <adrenotools/driver.h>
#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DEFINE(n) PFN_##n n;
WINDOWS_VK(DEFINE)
#undef DEFINE

static int custom;

// DXVK carries integer layer indices through float varyings as raw bits.
// On Qualcomm's drivers the SPIR-V DenormFlushToZero mode collapses these
// indices to zero (seen with 512.746 on an Adreno 650 and 512.676 on an
// Adreno 740). Keep the other float controls available. Mesa Turnip has the
// same vendor ID but Mesa's version numbers, and doesn't need this.
void windows_vk_properties2(VkPhysicalDevice gpu, VkPhysicalDeviceProperties2 *out)
{
    vkGetPhysicalDeviceProperties2(gpu, out);
    const VkPhysicalDeviceProperties *p = &out->properties;
    if (p->vendorID != 0x5143 || VK_VERSION_MAJOR(p->driverVersion) < 512) return;

    for (VkBaseOutStructure *s = out->pNext; s; s = s->pNext) {
        if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT_CONTROLS_PROPERTIES)
            ((VkPhysicalDeviceFloatControlsProperties *)s)->shaderDenormFlushToZeroFloat32 = VK_FALSE;
        if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES)
            ((VkPhysicalDeviceVulkan12Properties *)s)->shaderDenormFlushToZeroFloat32 = VK_FALSE;
    }
}

// Starts.begin skips this driver until the player asks to retry it.
static void report(const char *dir, const char *error)
{
    const char *path = getenv("PORTHUB_DRIVER_STATUS");
    FILE *f = path ? fopen(path, "w") : NULL;
    if (!f) return;
    fprintf(f, "state=fallback\ndir=%s\nerror=%s\n", dir, error);
    fclose(f);
}

// Called on the game thread, before Box64 gets any pointers. Never switch
// loaders once the game has a Vulkan handle or has cached a command.
static int bind_loader(void *lib)
{
    if (!lib) return 0;
#define LOAD(n) n = (PFN_##n)dlsym(lib, #n); if (!n) { fprintf(stderr, "[kd] missing " #n "\n"); return 0; }
    WINDOWS_VK(LOAD)
#undef LOAD
    return 1;
}

// As in tools/gpu-probe, a successful open can mean Android silently
// substituted its own driver. Check after the loader has enumerated GPUs.
static int mapped(const char *dir, const char *name)
{
    char path[PATH_MAX], resolved[PATH_MAX], line[PATH_MAX + 256];
    if (snprintf(path, sizeof path, "%s%s", dir, name) >= (int)sizeof path || !realpath(path, resolved)) return 0;
    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) return 0;
    int found = 0;
    while (fgets(line, sizeof line, maps)) {
        char *file = strchr(line, '/');
        if (!file) continue;
        file[strcspn(file, "\n")] = 0;
        if (!strcmp(file, resolved)) { found = 1; break; }
    }
    fclose(maps);
    return found;
}

static const char *try_driver(const char *dir, const char *name, const char *hooks)
{
    if (!hooks || !*hooks || !bind_loader(adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM,
            NULL, hooks, dir, name, NULL, NULL))) return "Couldn't load the selected driver.";
    VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_1 };
    VkInstanceCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app };
    VkInstance instance;
    VkResult result = vkCreateInstance(&ci, NULL, &instance);
    if (result != VK_SUCCESS) {
        fprintf(stderr, "[kd] driver test vkCreateInstance returned %d\n", result);
        return "Couldn't start Vulkan with the selected driver.";
    }
    VkPhysicalDevice gpu;
    uint32_t count = 1;
    result = vkEnumeratePhysicalDevices(instance, &count, &gpu);
    VkPhysicalDeviceProperties p = {0};
    if ((result == VK_SUCCESS || result == VK_INCOMPLETE) && count) vkGetPhysicalDeviceProperties(gpu, &p);
    int loaded = mapped(dir, name);
    vkDestroyInstance(instance, NULL);
    if (!loaded) return "Android didn't load the selected driver.";
    if (!p.apiVersion) return "The selected driver found no GPU.";
    if (p.apiVersion < VK_API_VERSION_1_1) return "The selected driver needs Vulkan 1.1.";
    return NULL;
}

int windows_vk_start(void)
{
    custom = 0;
    const char *dir = getenv("PORTHUB_DRIVER_DIR"), *name = getenv("PORTHUB_DRIVER_LIB");
    if (dir && *dir && name && *name) {
        fprintf(stderr, "[kd] trying graphics driver %s\n", name);
        // Mesa Turnip draws to tile memory first by default. Desktop games switch
        // targets too often for that, and on an Adreno 650 it lost the device.
        // DroidDeck runs its games this way too. Other drivers don't read it.
        setenv("TU_DEBUG", "sysmem", 0);
        const char *error = try_driver(dir, name, getenv("PORTHUB_DRIVER_HOOKS"));
        if (!error) {
            custom = 1;
            return 1;
        }
        fprintf(stderr, "[kd] %s Falling back to Android.\n", error);
        report(dir, error);
    }
    fprintf(stderr, "[kd] using Android's Vulkan loader\n");
    if (bind_loader(dlopen("libvulkan.so", RTLD_NOW))) return 1;
    fprintf(stderr, "[kd] couldn't start Android's Vulkan loader\n");
    return 0;
}

// DXVK can't recover from a lost device: the game would stay on its last picture for good.
void windows_vk_lost(void)
{
    fprintf(stderr, "[kd] the graphics driver stopped working; closing the game\n");
    if (custom) report(getenv("PORTHUB_DRIVER_DIR"), "It stopped working during the game.");
    fflush(NULL);
    _exit(15);
}

void windows_vk_used(const char *gpu)
{
    if (!custom) return;
    const char *path = getenv("PORTHUB_DRIVER_USED");
    FILE *f = path ? fopen(path, "w") : NULL;
    if (f) { fprintf(f, "%s\n", gpu); fclose(f); }
}
