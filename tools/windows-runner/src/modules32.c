// Only expose modules with a declared i386 ABI. Handles are opaque low
// values. Do not route GetProcAddress through the x64 shim or expose host
// addresses. Code gates stay read-only once a guest starts.
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>

extern void set_last_error(uint32_t);
extern uint32_t guest32_lookup(const char *dll, const char *name);
extern uint32_t guest32_image(void);
static const char *const libraries[] = {
    "kernel32.dll", "user32.dll", "xinput1_4.dll", "xinput1_3.dll",
    "xinput9_1_0.dll", "winmm.dll", "d3d9.dll", "dinput8.dll", "dsound.dll"
};
#define LIBS (sizeof libraries / sizeof libraries[0])
static unsigned references[LIBS];
static pthread_mutex_t module_lock = PTHREAD_MUTEX_INITIALIZER;

static int find_library(const char *s)
{
    if (!s) return -1;
    const char *name = s;
    for (; *s; s++) if (*s == '/' || *s == '\\') name = s + 1;
    for (unsigned i = 0; i < LIBS; ++i) {
        if (!strcasecmp(name, libraries[i]) ||
            (strlen(name) == strlen(libraries[i]) - 4 && !strncasecmp(name, libraries[i], strlen(name))))
            return i;
    }
    return -1;
}

void guest32_imported(const char *dll)
{
    int i = find_library(dll);
    if (i >= 0) references[i] = UINT32_MAX; // static import, process lifetime
}

#define BASE 0x71000000u
#define STEP 0x10000u
static uint32_t request(const char *op, const uint32_t *a)
{
    if (!strcmp(op,"GetProcAddress") || !strcmp(op,"FreeLibrary")) {
        unsigned n = (a[0] - BASE) / STEP;
        if (n >= LIBS || a[0] != BASE + n * STEP || !references[n]) {
            set_last_error(6);
            return 0;
        }
        if (!strcmp(op,"FreeLibrary")) {
            if (references[n] != UINT32_MAX) --references[n];
            return 1;
        }
        if (a[1] < 65536) { set_last_error(127); return 0; }
        const char *name = (void *)(uintptr_t)a[1];
        uint32_t proc = guest32_lookup(libraries[n], name);
        if (!proc) set_last_error(127);
        return proc;
    }
    int load = !strncmp(op, "LoadLibrary", 11);
    if (!a[0] && !load) return guest32_image();
    char narrow[260];
    const char *name = (void *)(uintptr_t)a[0];
    if (a[0] && op[strlen(op)-1] == 'W') {
        const uint16_t *wide = (void *)(uintptr_t)a[0];
        for (unsigned i = 0; ; ++i) {
            if (i == sizeof narrow || wide[i] > 127) { set_last_error(126); return 0; }
            narrow[i] = wide[i];
            if (!wide[i]) break;
        }
        name = narrow;
    }
    int index = find_library(name);
    if (index < 0 || (!load && !references[index]) ||
        (!strcmp(libraries[index],"d3d9.dll") && !getenv("KD_DXVK9_BUNDLED"))) {
        set_last_error(126);
        return 0;
    }
    if (load && references[index] != UINT32_MAX) ++references[index];
    return BASE + index * STEP;
}

uint32_t guest32_module(const char *op, const uint32_t *args)
{
    pthread_mutex_lock(&module_lock);
    uint32_t result = request(op, args);
    pthread_mutex_unlock(&module_lock);
    return result;
}
