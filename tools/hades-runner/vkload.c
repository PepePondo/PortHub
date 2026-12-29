#define _GNU_SOURCE
#include "vkload.h"
#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <adrenotools/driver.h>

#define DEFINE(n) PFN_##n n;
HADES_VK(DEFINE)
#undef DEFINE

static void *vk_lib;
static int vk_custom_user;
static char vk_driver_dir[PATH_MAX];
static char vk_driver_lib[NAME_MAX + 1];
int hades_vk_using_custom(void) { return vk_custom_user; }
int hades_vk_ready(void) { return vk_lib != NULL; }

static const char *alias_core(const char *name)
{
    static const struct { const char *alias, *core; } aliases[] = {
        {"vkGetPhysicalDeviceFeatures2KHR", "vkGetPhysicalDeviceFeatures2"},
        {"vkGetPhysicalDeviceProperties2KHR", "vkGetPhysicalDeviceProperties2"},
        {"vkGetPhysicalDeviceMemoryProperties2KHR", "vkGetPhysicalDeviceMemoryProperties2"},
        {"vkGetPhysicalDeviceFormatProperties2KHR", "vkGetPhysicalDeviceFormatProperties2"},
        {"vkGetPhysicalDeviceQueueFamilyProperties2KHR", "vkGetPhysicalDeviceQueueFamilyProperties2"},
        {"vkCreateDescriptorUpdateTemplateKHR", "vkCreateDescriptorUpdateTemplate"},
        {"vkDestroyDescriptorUpdateTemplateKHR", "vkDestroyDescriptorUpdateTemplate"},
        {"vkUpdateDescriptorSetWithTemplateKHR", "vkUpdateDescriptorSetWithTemplate"},
        {"vkGetBufferMemoryRequirements2KHR", "vkGetBufferMemoryRequirements2"},
        {"vkGetImageMemoryRequirements2KHR", "vkGetImageMemoryRequirements2"},
    };
    for (size_t i = 0; i < sizeof aliases / sizeof aliases[0]; ++i)
        if (!strcmp(name, aliases[i].alias)) return aliases[i].core;
    return NULL;
}

void *hades_vk_lookup(const char *name)
{
    if (!name) return NULL;
    hades_vk_ensure();
    if (!vk_lib) return NULL;
    void *p = dlsym(vk_lib, name);
    if (!p) {
        const char *core = alias_core(name);
        if (core) p = dlsym(vk_lib, core);
    }
    return p;
}

static int load_symbols(void *lib)
{
    if (!lib) return 0;
#define LOAD(n) n = (PFN_##n)dlsym(lib, #n); if (!n) { fprintf(stderr, "[hades] missing " #n "\n"); return 0; }
    HADES_VK(LOAD)
#undef LOAD
    return 1;
}

static void trim_trailing_slashes(char *s)
{
    size_t n = strlen(s);
    while (n > 1 && s[n - 1] == '/') s[--n] = '\0';
}

static void write_env_line(const char *env, const char *text)
{
    const char *path = getenv(env);
    if (!path || !*path) return;
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%s\n", text ? text : "");
    fflush(f);
    fclose(f);
}

void hades_vk_write_used(const char *name)
{
    if (vk_custom_user && name && *name) write_env_line("PORTHUB_DRIVER_USED", name);
}

// The state file PortHub's BridgeProvider reads: "error" and "dir" tell it the requested driver fell back.
static void write_status(const char *state, const char *error)
{
    const char *path = getenv("PORTHUB_DRIVER_STATUS");
    if (!path || !*path) return;
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "state=%s\nrequested=%s\ndir=%s\n", state ? state : "", vk_driver_lib, vk_driver_dir);
    if (error && *error) fprintf(f, "error=%s\n", error);
    fflush(f);
    fclose(f);
}

static void *open_system_vulkan(void)
{
    void *lib = dlopen("libvulkan.so", RTLD_NOW);
    if (!lib) lib = dlopen("/system/lib64/libvulkan.so", RTLD_NOW);
    return lib;
}

int hades_vk_selected_loaded(void)
{
    if (!vk_custom_user) return 1;
    char path[PATH_MAX * 2];
    snprintf(path, sizeof path, "%s/%s", vk_driver_dir, vk_driver_lib);
    // The driver's folder can appear in /proc/self/maps under an equivalent path
    // (for example /data/data/... although /data/user/0/... was requested). Also accept its name + library.
    const char *folder = strrchr(vk_driver_dir, '/');
    folder = folder ? folder + 1 : vk_driver_dir;
    char suffix[PATH_MAX + NAME_MAX + 3];
    snprintf(suffix, sizeof suffix, "/%s/%s", folder, vk_driver_lib);
    int use_suffix = folder[0] && strcmp(folder, ".") && strcmp(folder, "..");
    FILE *f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    char line[1024];
    int found = 0;
    while (!found && fgets(line, sizeof line, f))
        if (strstr(line, path) || (use_suffix && strstr(line, suffix))) found = 1;
    fclose(f);
    return found;
}

int hades_vk_fallback(const char *error)
{
    fprintf(stderr, "[hades] custom Vulkan driver failed (%s); using Android's driver\n", error ? error : "unknown error");
    void *lib = open_system_vulkan();
    vk_lib = load_symbols(lib) ? lib : NULL;
    vk_custom_user = 0;
    write_status("fallback", error ? error : "custom driver failed");
    return hades_vk_ready();
}

void hades_vk_ensure(void)
{
    if (vk_lib) return;
    vk_custom_user = 0;
    const char *dir = getenv("PORTHUB_DRIVER_DIR");
    const char *lib = getenv("PORTHUB_DRIVER_LIB");
    if (dir && *dir && lib && *lib) {
        snprintf(vk_driver_dir, sizeof vk_driver_dir, "%s", dir);
        trim_trailing_slashes(vk_driver_dir);
        snprintf(vk_driver_lib, sizeof vk_driver_lib, "%s", lib);
        char dir_slash[PATH_MAX + 2];
        snprintf(dir_slash, sizeof dir_slash, "%s/", vk_driver_dir);
        const char *hooks = getenv("PORTHUB_DRIVER_HOOKS");
        char self_hooks[PATH_MAX];
        if (!hooks || !*hooks) {
            hooks = NULL;
            Dl_info info;
            if (dladdr((void *)hades_vk_ensure, &info) && info.dli_fname) {
                snprintf(self_hooks, sizeof self_hooks, "%s", info.dli_fname);
                char *slash = strrchr(self_hooks, '/');
                if (slash) {
                    *slash = 0;
                    hooks = self_hooks;
                }
            }
        }
        fprintf(stderr, "[hades] custom Vulkan driver: %s/%s (hooks: %s)\n", vk_driver_dir, vk_driver_lib, hooks ? hooks : "(none)");
        if (!hooks || !*hooks) {
            write_status("fallback", "no hooks directory for the custom Vulkan driver");
        } else {
            void *h = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, NULL, hooks,
                                                 dir_slash, vk_driver_lib, NULL, NULL);
            if (load_symbols(h)) {
                vk_lib = h;
                vk_custom_user = 1;
                return;
            }
            fprintf(stderr, "[hades] could not open custom Vulkan driver %s/%s\n", vk_driver_dir, vk_driver_lib);
            write_status("fallback", "could not open custom Vulkan driver");
        }
    }
    void *system = open_system_vulkan();
    if (!load_symbols(system)) {
        fprintf(stderr, "[hades] cannot load required Vulkan commands\n");
        return;
    }
    vk_lib = system;
    vk_custom_user = 0;
}
