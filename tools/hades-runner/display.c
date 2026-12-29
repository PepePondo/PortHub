// Win64 display data for a single landscape output. The CLI probe has no
// Android window. Stop explicitly when the game requests one.
#include "display.h"
#include "../macos-runner/src/m0.h"
#include "shim.h"
#include <android/log.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>

typedef struct { int left, top, right, bottom; } rect_t;
typedef struct { u32 size; rect_t monitor, work; u32 flags; } monitor_t;
typedef struct {
    u32 size;
    WCHAR16 name[32], description[128];
    u32 flags;
    WCHAR16 id[128], key[128];
} display_t;
_Static_assert(sizeof(display_t) == 840, "DISPLAY_DEVICEW");
static const char name[] = "\\\\.\\DISPLAY1";
static rect_t screen = {0, 0, 1280, 720};
static char monitor, dc;

#define MAX_MODES 8
static int native_w = 1280, native_h = 720;
static int render_w = 1280, render_h = 720;
static int modes_built, mode_count, mode_w[MAX_MODES], mode_h[MAX_MODES];
static const int candidates[] = {1080, 720, 540};

static int mode_width(int height)
{
    long long w = ((long long)native_w * height + native_h / 2) / native_h;
    w &= ~1LL;
    return w > 2 ? (int)w : 2;
}

static int find_height(int height)
{
    for (int i = 0; i < mode_count; ++i)
        if (mode_h[i] == height) return i;
    return -1;
}

static void add_mode(int height)
{
    if (height <= 0 || find_height(height) >= 0 || mode_count >= MAX_MODES) return;
    mode_h[mode_count] = height;
    mode_w[mode_count] = mode_width(height);
    ++mode_count;
}

static void ensure_modes(void)
{
    if (modes_built) return;
    modes_built = 1;
    mode_count = 0;
    // Full native resolution first, then lower heights that fit the same aspect ratio.
    add_mode(native_h);
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0]; ++i)
        if (candidates[i] < native_h) add_mode(candidates[i]);
    if (!mode_count) add_mode(native_h);
}

static void save_resolution(int height)
{
    FILE *f = fopen("porthub_resolution.tmp", "w");
    if (!f) return;
    int ok = fprintf(f, "%d\n", height) > 0 && fclose(f) == 0;
    if (!ok) { unlink("porthub_resolution.tmp"); return; }
    if (rename("porthub_resolution.tmp", "porthub_resolution.txt")) unlink("porthub_resolution.tmp");
}

static int saved_height(void)
{
    char prop[PROP_VALUE_MAX];
    if (__system_property_get("debug.porthub.hades.render_height", prop) > 0) {
        int h = atoi(prop);
        if (find_height(h) >= 0) return h;
    }
    FILE *f = fopen("porthub_resolution.txt", "r");
    if (f) {
        int h = 0;
        int ok = fscanf(f, "%d", &h) == 1;
        fclose(f);
        if (ok && find_height(h) >= 0) return h;
    }
    return native_h;
}

static void apply_render_height(int height)
{
    int i = find_height(height);
    if (i < 0) i = find_height(native_h);
    if (i < 0) i = 0;
    render_h = mode_h[i];
    render_w = mode_w[i];
    screen.left = screen.top = 0;
    screen.right = render_w;
    screen.bottom = render_h;
}

void display_size(int *width, int *height)
{
    if (width) *width = render_w;
    if (height) *height = render_h;
}

void display_render_size(int *width, int *height)
{
    if (width) *width = render_w;
    if (height) *height = render_h;
}

// From a place on the screen to the engine's. It measures the mouse in the screen size it asked for when it started, also
// after the player chose another resolution.
static int asked_w, asked_h;

void display_to_game(float *x, float *y)
{
    *x = *x * (asked_w ? asked_w : render_w) / native_w;
    *y = *y * (asked_h ? asked_h : render_h) / native_h;
}

int display_set_render_size(int width, int height)
{
    ensure_modes();
    if (width <= 0 || height <= 0) return 0;
    int i = -1;
    for (int k = 0; k < mode_count; ++k)
        if (mode_h[k] == height && abs(mode_w[k] - width) <= 4) { i = k; break; }
    if (i < 0) {
        __android_log_print(ANDROID_LOG_INFO, "hades_res", "ignored window size %dx%d", width, height);
        return 0;
    }
    int same = render_w == width && render_h == height;
    render_w = width;
    render_h = height;
    screen.left = screen.top = 0;
    screen.right = render_w;
    screen.bottom = render_h;
    save_resolution(height);
    __android_log_print(ANDROID_LOG_INFO, "hades_res", "resolution %dx%d%s", render_w, render_h, same ? " (same)" : "");
    return 1;
}

static int enum_devices(const WCHAR16 *parent, u32 index, display_t *out, u32 flags)
{
    (void)flags;
    if (index || !out || out->size < sizeof *out) return 0;
    *out = (display_t){ .size = sizeof *out, .flags = parent ? 3 : 5 };
    u2w(parent ? "\\\\.\\DISPLAY1\\Monitor0" : name, out->name, 32);
    u2w(parent ? "Android Display" : "Android Vulkan", out->description, 128);
    return 1;
}

static int enum_modes(const WCHAR16 *device, u32 index, uint8_t *mode)
{
    (void)device;
    ensure_modes();
    if (!mode) return 0;
    int w, h;
    if (index == UINT32_MAX || index == UINT32_MAX - 1) {
        w = render_w;
        h = render_h;
        if (!asked_w) { asked_w = w; asked_h = h; }
    } else if (index < (u32)mode_count) {
        w = mode_w[index];
        h = mode_h[index];
    } else return 0;
    uint16_t size;
    memcpy(&size, mode + 68, 2);
    if (size < 188) return 0;
    memset(mode, 0, size);
    u2w(name, (WCHAR16 *)mode, 32);
    memcpy(mode + 68, &size, 2);
    u32 fields = 0x5c0000; // bits per pixel, width, height, refresh rate
    u32 values[] = {32, (u32)w, (u32)h, 0, 60};
    memcpy(mode + 72, &fields, sizeof fields);
    memcpy(mode + 168, values, sizeof values);
    return 1;
}

static int get_rect(void *hwnd, rect_t *out)
{
    (void)hwnd;
    if (!out) return 0;
    *out = screen;
    return 1;
}
static void *primary(void) { return &monitor; }
static void *context(void) { return &dc; }
static int release(void) { return 1; }
static int info(void *handle, monitor_t *out, int wide)
{
    if (handle != &monitor || !out || out->size < sizeof *out) return 0;
    out->monitor = out->work = screen;
    out->flags = 1;
    if (wide && out->size >= sizeof *out + 64) u2w(name, (WCHAR16 *)(out + 1), 32);
    if (!wide && out->size >= sizeof *out + 32) memcpy(out + 1, name, sizeof name);
    return 1;
}
static int info_w(void *h, monitor_t *out) { return info(h, out, 1); }
static int info_a(void *h, monitor_t *out) { return info(h, out, 0); }
static int enum_monitors(u64 hdc, const rect_t *clip, void *cb, u64 data)
{
    rect_t r = screen;
    if (clip) {
        if (clip->left > r.left) r.left = clip->left;
        if (clip->top > r.top) r.top = clip->top;
        if (clip->right < r.right) r.right = clip->right;
        if (clip->bottom < r.bottom) r.bottom = clip->bottom;
        if (r.left >= r.right || r.top >= r.bottom) return 1;
    }
    return cb && bx_call(cb, 4, (u64)&monitor, hdc, (u64)&r, data);
}
static int metric(int key)
{
    switch (key) {
        case 0: case 16: case 78: return screen.right;
        case 1: case 17: case 79: return screen.bottom;
        case 80: return 1;
        default: return 0;
    }
}
static int caps(void *handle, int key)
{
    (void)handle;
    switch (key) {
        case 8: case 118: return screen.right;
        case 10: case 117: return screen.bottom;
        case 12: return 32;
        case 14: return 1;
        case 88: case 90: return 96;
        case 116: return 60;
        default: return 0;
    }
}
static void *wndproc;
static int active;
static int register_window(const u64 *cls)
{
    wndproc = (void *)cls[1];
    return 1;
}
static void *replace_proc(void *hwnd, int key, void *proc)
{
    (void)hwnd;
    if (key != -4) return NULL;
    void *prev = wndproc;
    wndproc = proc;
    return prev;
}
static u64 send(void *hwnd, u32 msg, u64 wp, u64 lp)
{
    return wndproc ? bx_call(wndproc, 4, (u64)hwnd, (u64)msg, wp, lp) : 0;
}
static u64 call_proc(void *proc, void *hwnd, u32 msg, u64 wp, u64 lp)
{
    return proc ? bx_call(proc, 4, (u64)hwnd, (u64)msg, wp, lp) : 0;
}
// A finger on the game itself is the mouse. The engine learns of it from window messages, on the thread that asks for them.
// While a controller was used last, a click goes to what that had chosen, until the engine has seen the pointer move. So a
// finger first arrives a little beside its place, then on it, and only then presses. The engine takes the place from
// WM_MOUSEMOVE, but only looks at it when WM_INPUT says that the mouse moved, as Windows does for a real one.
static int mouse_x, mouse_y, moved_x, moved_y;

static u32 raw_input(void *handle, u32 command, void *data, u32 *size, u32 header)
{
    struct { u32 type, size; u64 device, wparam; uint16_t flags, unused; u32 buttons, raw_buttons; int32_t x, y; u32 extra; }
        r = { .size = sizeof r, .x = moved_x, .y = moved_y }; // RAWINPUT of a mouse, moved by x and y
    _Static_assert(sizeof r == 48, "RAWINPUT");
    (void)handle; (void)header;
    if (command != 0x10000003 || !size) return (u32)-1; // RID_INPUT
    if (!data) { *size = sizeof r; return 0; }
    u32 n = *size < sizeof r ? *size : sizeof r; // the engine's keyboard asks with less room, and only reads the type
    memcpy(data, &r, n);
    return n;
}

static void mouse(u32 msg, int x, int y, int down)
{
    moved_x = x - mouse_x; moved_y = y - mouse_y;
    mouse_x = x; mouse_y = y;
    send(&screen, msg, down, (u64)(y & 0xffff) << 16 | (x & 0xffff));
    if (moved_x || moved_y) send(&screen, 0xff, 0, 1); // WM_INPUT
}

static void touch_as_mouse(void)
{
    enum { STEP_MS = 50, BESIDE = 12 }; // the engine asks for more than 8 pixels at 1080p
    static enum { IDLE, ARRIVED, ON_IT, PRESSED } step;
    static u64 since;
    int down = __atomic_load_n(&m0_pad.touch_down, __ATOMIC_ACQUIRE);
    if (step == IDLE && !down) return;
    int x = __atomic_load_n(&m0_pad.touch_x, __ATOMIC_RELAXED), y = __atomic_load_n(&m0_pad.touch_y, __ATOMIC_RELAXED);
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    u64 now = (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000;
    if (step == IDLE) {
        mouse(0x200, x < BESIDE ? x + BESIDE : x - BESIDE, y, 0); // WM_MOUSEMOVE
        step = ARRIVED;
        since = now;
        return;
    }
    int passed = now - since >= STEP_MS;
    if (step == ARRIVED ? passed : x != mouse_x || y != mouse_y) mouse(0x200, x, y, step == PRESSED);
    if (!passed || (step == PRESSED && down)) return;
    if (step == ON_IT) mouse(0x201, x, y, 1); // WM_LBUTTONDOWN
    else if (step == PRESSED) mouse(0x202, x, y, 0); // WM_LBUTTONUP
    step = step == PRESSED ? IDLE : step + 1;
    since = now;
}
static int peek(void)
{
    if (!active && wndproc) {
        active = 1;
        send(&screen, 0x1c, 1, 0); // WM_ACTIVATEAPP
        send(&screen, 6, 1, 0);    // WM_ACTIVATE
        send(&screen, 7, 0, 0);    // WM_SETFOCUS
    }
    if (wndproc) touch_as_mouse();
    return 0;
}
static u64 set_window_pos(void *hwnd, void *after, int x, int y, int cx, int cy, u32 flags)
{
    (void)hwnd; (void)after; (void)x; (void)y;
    // SWP_NOSIZE (0x0001): position-only calls don't change the render size.
    if (!(flags & 0x0001) && cx > 0 && cy > 0) {
        __android_log_print(ANDROID_LOG_INFO, "hades_res", "SetWindowPos %dx%d flags=0x%x", cx, cy, flags);
        display_set_render_size(cx, cy);
    }
    return 1;
}
int has_window;
void display_window(int width, int height)
{
    if (width <= 0 || height <= 0) return;
    if (width < height) { int t = width; width = height; height = t; }
    native_w = width;
    native_h = height;
    modes_built = 0;
    ensure_modes();
    apply_render_height(saved_height());
    has_window = 1;
    __android_log_print(ANDROID_LOG_INFO, "hades_res", "display %dx%d -> render %dx%d", native_w, native_h, render_w, render_h);
}
static void *window_requested(void)
{
    fprintf(stderr, "[hades] CreateWindowExW reached, NativeActivity required\n");
    if (!has_window) _Exit(11);
    fprintf(stderr, "[hades] Android window %dx%d\n", screen.right, screen.bottom);
    return &screen;
}
#define USER(n,fn) {"USER32.dll", #n, (void *)(fn), 0}
#define GDI(n,fn) {"GDI32.dll", #n, (void *)(fn), 0}
bx_import_t hades_display[] = {
    USER(RegisterClassW, register_window), USER(SetWindowLongPtrA, replace_proc),
    USER(SendMessageA, send), USER(CallWindowProcA, call_proc), USER(PeekMessageA, peek), USER(GetRawInputData, raw_input),
    USER(EnumDisplayDevicesW, enum_devices), USER(EnumDisplaySettingsW, enum_modes),
    USER(MonitorFromWindow, primary), USER(MonitorFromPoint, primary),
    USER(GetMonitorInfoA, info_a), USER(GetMonitorInfoW, info_w),
    USER(EnumDisplayMonitors, enum_monitors), USER(GetSystemMetrics, metric),
    USER(GetClientRect, get_rect), USER(GetWindowRect, get_rect), USER(SetWindowPos, set_window_pos), USER(GetDC, context), USER(ReleaseDC, release), USER(SetProcessDPIAware, release),
    GDI(CreateDCW, context), GDI(GetDeviceCaps, caps), GDI(DeleteDC, release),
    USER(CreateWindowExW, window_requested),
    {0}
};
