/* The optional driver comes from PortHub's signed install. No paths from
 * intents, environment variables, game files or public storage are accepted. */
#include <adrenotools/driver.h>
#include <dlfcn.h>
#include <limits.h>
#include <string.h>

extern "C" __attribute__((visibility("default"))) void *ffx_driver_open() {
    Dl_info self{};
    if (!dladdr(reinterpret_cast<void *>(&ffx_driver_open), &self) || !self.dli_fname)
        return nullptr;
    const char *slash = strrchr(self.dli_fname, '/');
    if (!slash || self.dli_fname[0] != '/') return nullptr;
    const size_t n = slash - self.dli_fname;
    char hooks[PATH_MAX], driver[PATH_MAX];
    if (n == 0 || n + 2 > sizeof driver) return nullptr;
    memcpy(hooks, self.dli_fname, n);
    hooks[n] = 0;
    memcpy(driver, self.dli_fname, n + 1);
    driver[n + 1] = 0;
    return adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM,
            nullptr, hooks, driver, "libvulkan_turnip.so", nullptr, nullptr);
}
