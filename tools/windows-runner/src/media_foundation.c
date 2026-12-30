// Media Foundation lifetime is shared by all DLLs and threads in the guest.
// This does not implement media sessions, codecs or streaming.
#include "shim.h"
#include <pthread.h>

static pthread_mutex_t platform_lock = PTHREAD_MUTEX_INITIALIZER;
static u32 platform_refs;

static u64 mf_startup(u32 version, u32 flags)
{
    // Windows checks the SDK version in the high word, including on nested
    // calls. The low API revision is not a minimum version requirement.
    if ((version >> 16) > 2) return 0xc00d36e3u; // MF_E_BAD_STARTUP_VERSION

    // FULL and LITE share the same lifetime. Android sockets need no startup.
    (void)flags;
    pthread_mutex_lock(&platform_lock);
    if (platform_refs == UINT32_MAX) {
        pthread_mutex_unlock(&platform_lock);
        return 0x8007000eu; // E_OUTOFMEMORY
    }
    ++platform_refs;
    pthread_mutex_unlock(&platform_lock);
    return 0;
}

static u64 mf_shutdown(void)
{
    pthread_mutex_lock(&platform_lock);
    if (platform_refs) --platform_refs;
    pthread_mutex_unlock(&platform_lock);
    return 0;
}

// MFPlat is the SDK import library. Keep the runner's existing MF alias.
bx_import_t win_mf_imports[] = {
    {"MFPlat.dll", "MFStartup", (void *)mf_startup, 0},
    {"MFPlat.dll", "MFShutdown", (void *)mf_shutdown, 0},
    {"MF.dll", "MFStartup", (void *)mf_startup, 0},
    {"MF.dll", "MFShutdown", (void *)mf_shutdown, 0},
    {0}
};
