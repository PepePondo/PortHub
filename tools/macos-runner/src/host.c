// Android host for m0 (test APK com.porthub.h2test): a NativeActivity whose native thread
//  - waits for the window, then starts the loader (m0_main) on its own thread with the game files from the app's external dir
//  - turns gamepad / touch input into m0_pad (read by the SDL stand-ins in sdl.c)
#define _GNU_SOURCE
#include <jni.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <android/native_window.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "android_native_app_glue.h"
#include "m0.h"

#define TAG "h2m0"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)

extern int m0_main(int argc, char **argv, char **envp);
extern void m0_set_window(ANativeWindow *window);
extern char **environ;

// The game got going, or ended by itself: PortHub needn't offer a safe start (dev.porthub.bridge.Starts).
void m0_started_ok(void) { const char *f = getenv("PORTHUB_STARTING"); if (f) unlink(f); }

static char g_bin[512];
static int g_started;

static void *game_thread(void *arg) {
    (void)arg;
    // big cores (4-7 on SD865), like taskset f0 in the shell runs
    cpu_set_t cs; CPU_ZERO(&cs); for (int i = 4; i < 8; i++) CPU_SET(i, &cs);
    sched_setaffinity(0, sizeof cs, &cs);
    char *argv[] = { "m0", g_bin, NULL };
    int r = m0_main(2, argv, environ);
    LOGI("game main returned %d", r);
    fflush(stderr);
    if (r == 0) m0_started_ok();
    _exit(r);
    return NULL;
}

// test hook: while <root>/pad.txt exists, its "lx ly [buttons-hex]" (floats -1..1) replaces the left stick
static char g_padf[512];
static void *pad_thread(void *arg) {
    (void)arg; int was = 0;
    for (;;) {
        usleep(30000);
        FILE *f = fopen(g_padf, "r");
        if (!f) { if (was) { m0_pad.axis[0] = m0_pad.axis[1] = 0; __atomic_store_n(&m0_pad.buttons, 0, __ATOMIC_RELAXED); was = 0; } continue; }
        float x = 0, y = 0; unsigned b = 0;
        int n = fscanf(f, "%f %f %x", &x, &y, &b); fclose(f);
        if (n >= 2) {
            m0_pad.connected = 1;
            __atomic_store_n(&m0_pad.axis[0], (int16_t)(x * 32767), __ATOMIC_RELAXED);
            __atomic_store_n(&m0_pad.axis[1], (int16_t)(y * 32767), __ATOMIC_RELAXED);
            if (n == 3) { __atomic_store_n(&m0_pad.buttons, b, __ATOMIC_RELAXED); __atomic_or_fetch(&m0_pad.latched, b, __ATOMIC_RELAXED); }
            was = 1;
        }
    }
    return NULL;
}
// assets/porthub.properties, written by PortHub when it builds the app: root= (folder holding the .app),
// exe= (the executable, relative to root), home= (the game's home folder: saves, settings), log= (log file)
static char p_root[512], p_exe[512], p_home[512], p_log[512];
static void read_props(struct android_app *app) {
    AAsset *a = AAssetManager_open(app->activity->assetManager, "porthub.properties", AASSET_MODE_BUFFER);
    if (!a) return;
    size_t n = AAsset_getLength(a); char *buf = malloc(n + 1);
    memcpy(buf, AAsset_getBuffer(a), n); buf[n] = 0; AAsset_close(a);
    for (char *line = strtok(buf, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char *eq = strchr(line, '='); if (!eq) continue; *eq = 0; const char *v = eq + 1;
        if (!strcmp(line, "root")) snprintf(p_root, sizeof p_root, "%s", v);
        else if (!strcmp(line, "exe")) snprintf(p_exe, sizeof p_exe, "%s", v);
        else if (!strcmp(line, "home")) snprintf(p_home, sizeof p_home, "%s", v);
        else if (!strcmp(line, "log")) snprintf(p_log, sizeof p_log, "%s", v);
    }
    free(buf);
}
static void start_game(struct android_app *app) {
    const char *ext = app->activity->externalDataPath;   // /storage/emulated/0/Android/data/<pkg>/files
    char root[512], home[512], log[512], w[16], h[16];
    read_props(app);
    // without porthub.properties (a test build): everything in the app's own folder, executable "Hades II"
    if (p_root[0]) snprintf(root, sizeof root, "%s", p_root); else snprintf(root, sizeof root, "%s/h2m0", ext);
    if (p_home[0]) snprintf(home, sizeof home, "%s", p_home); else snprintf(home, sizeof home, "%s/home", root);
    if (p_log[0]) snprintf(log, sizeof log, "%s", p_log); else snprintf(log, sizeof log, "%s/h2.log", root);
    snprintf(g_bin, sizeof g_bin, "%s/%s", root, p_exe[0] ? p_exe : "Hades II");
    { char d[512]; snprintf(d, sizeof d, "%s", log); char *sl = strrchr(d, '/'); if (sl) { *sl = 0; mkdir(d, 0777); } }
    mkdir(home, 0777);
    { char prev[520]; snprintf(prev, sizeof prev, "%s", log); char *dot = strrchr(prev, '.'); if (dot) *dot = 0; strcat(prev, ".prev.log"); rename(log, prev); }   // keep the last session's log (crash reports)
    freopen(log, "w", stderr);
    setvbuf(stderr, NULL, _IOLBF, 0);
    // env.txt in the root folder: extra KEY=VALUE lines for test runs (one per line)
    char envf[512]; snprintf(envf, sizeof envf, "%s/env.txt", root);
    FILE *f = fopen(envf, "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            char *eq = strchr(line, '=');
            if (eq && line[0] != '#') { *eq = 0; setenv(line, eq + 1, 1); }
        }
        fclose(f);
    }
    setenv("H2_ROOT", root, 0);
    setenv("H2_HOME", home, 0);
    setenv("M0_TRAP", "continue", 0);
    snprintf(w, sizeof w, "%d", ANativeWindow_getWidth(app->window));
    snprintf(h, sizeof h, "%d", ANativeWindow_getHeight(app->window));
    setenv("H2_W", w, 0); setenv("H2_H", h, 0);
    LOGI("starting: root %s, window %sx%s, log %s", root, w, h, log);
    pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 16 << 20);
    pthread_create(&t, &a, game_thread, NULL);
    snprintf(g_padf, sizeof g_padf, "%s/pad.txt", root);
    pthread_t pt; pthread_create(&pt, NULL, pad_thread, NULL);
}

static void on_cmd(struct android_app *app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW:
        m0_set_window(app->window);
        if (!g_started && app->window) { g_started = 1; start_game(app); }
        break;
    case APP_CMD_TERM_WINDOW: m0_set_window(NULL); break;
    case APP_CMD_GAINED_FOCUS: break;
    default: break;
    }
}

// SDL controller buttons: A B X Y BACK GUIDE START LSTICK RSTICK LSHOULDER RSHOULDER UP DOWN LEFT RIGHT
static int map_key(int k) {
    switch (k) {
    case AKEYCODE_BUTTON_A: case AKEYCODE_DPAD_CENTER: return 0;
    case AKEYCODE_BUTTON_B: case AKEYCODE_BACK: return 1;
    case AKEYCODE_BUTTON_X: return 2;
    case AKEYCODE_BUTTON_Y: return 3;
    case AKEYCODE_BUTTON_SELECT: return 4;
    case AKEYCODE_BUTTON_MODE: return 5;
    case AKEYCODE_BUTTON_START: return 6;
    case AKEYCODE_BUTTON_THUMBL: return 7;
    case AKEYCODE_BUTTON_THUMBR: return 8;
    case AKEYCODE_BUTTON_L1: return 9;
    case AKEYCODE_BUTTON_R1: return 10;
    case AKEYCODE_DPAD_UP: return 11;
    case AKEYCODE_DPAD_DOWN: return 12;
    case AKEYCODE_DPAD_LEFT: return 13;
    case AKEYCODE_DPAD_RIGHT: return 14;
    default: return -1;
    }
}
static int16_t ax(float v) { if (v > 1) v = 1; if (v < -1) v = -1; return (int16_t)(v * 32767); }
// sticks: per half-axis calibration (some sticks fall short of full travel in one direction, and the game
// wants near-full deflection for menus), plus an outer deadzone so ~90% of the observed range counts as full
static float g_cal[4][2] = { { .8f, .8f }, { .8f, .8f }, { .8f, .8f }, { .8f, .8f } };   // max seen, [axis][neg,pos]
static float stick(int a, float v) {
    float m = v < 0 ? -v : v; int h = v > 0;
    if (m > g_cal[a][h]) g_cal[a][h] = m;
    float r = m / (g_cal[a][h] * .9f);
    if (r > 1) r = 1;
    return v < 0 ? -r : r;
}
static int16_t trig(float v) { if (v < 0) v = 0; if (v > 1) v = 1; return (int16_t)(v * 32767); }
static uint32_t g_hat;          // dpad bits from the hat axes
static uint32_t g_keys;         // bits from key events
static int16_t g_axis[6];       // the controller's sticks and triggers
static int g_l2key, g_r2key;    // digital L2/R2 (keycodes) when the triggers have no axis
// PortHub's touch controls (dev.porthub.touch), set from Java on the main thread
static uint32_t g_touch;
static int16_t g_touch_axis[6];
static int g_suspended;         // the quick menu is open: the game gets nothing
static pthread_mutex_t g_in = PTHREAD_MUTEX_INITIALIZER;

// The controller and the touch controls are one pad to the game. Of two sticks, the one pushed further counts. Call with g_in held.
static void publish(void) {
    uint32_t b = g_suspended ? 0 : g_keys | g_hat | g_touch, was = __atomic_exchange_n(&m0_pad.buttons, b, __ATOMIC_RELAXED);
    if (b & ~was) __atomic_or_fetch(&m0_pad.latched, b & ~was, __ATOMIC_RELAXED);   // a tap shorter than a frame still counts
    for (int i = 0; i < 6; i += 2) {
        int16_t *t = g_touch_axis + i, *p = g_axis + i;
        int use = i < 4 && t[0] * t[0] / 4 + t[1] * t[1] / 4 > p[0] * p[0] / 4 + p[1] * p[1] / 4;
        for (int k = 0; k < 2; k++) {
            int16_t v = i == 4 ? (t[k] > p[k] ? t[k] : p[k]) : use ? t[k] : p[k];
            __atomic_store_n(&m0_pad.axis[i + k], g_suspended ? 0 : v, __ATOMIC_RELAXED);
        }
    }
}

JNIEXPORT void JNICALL Java_dev_porthub_macosrunner_GameActivity_nativePad(JNIEnv *e, jclass c, jint buttons, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat l2, jfloat r2) {
    (void)e; (void)c;
    pthread_mutex_lock(&g_in);
    g_touch = (uint32_t)buttons & 0x7fff;
    g_touch_axis[0] = ax(lx); g_touch_axis[1] = ax(ly); g_touch_axis[2] = ax(rx); g_touch_axis[3] = ax(ry);
    g_touch_axis[4] = trig(l2); g_touch_axis[5] = trig(r2);
    publish();
    pthread_mutex_unlock(&g_in);
}
JNIEXPORT void JNICALL Java_dev_porthub_macosrunner_GameActivity_nativeTouch(JNIEnv *e, jclass c, jfloat x, jfloat y, jboolean down) {
    (void)e; (void)c;
    __atomic_store_n(&m0_pad.touch_x, (int)x, __ATOMIC_RELAXED);
    __atomic_store_n(&m0_pad.touch_y, (int)y, __ATOMIC_RELAXED);
    __atomic_store_n(&m0_pad.touch_down, down && !__atomic_load_n(&g_suspended, __ATOMIC_RELAXED), __ATOMIC_RELAXED);
}
JNIEXPORT void JNICALL Java_dev_porthub_macosrunner_GameActivity_nativeSuspend(JNIEnv *e, jclass c, jboolean on) {
    (void)e; (void)c;
    pthread_mutex_lock(&g_in);
    __atomic_store_n(&g_suspended, on ? 1 : 0, __ATOMIC_RELAXED);
    if (on) { __atomic_store_n(&m0_pad.touch_down, 0, __ATOMIC_RELAXED); __atomic_store_n(&m0_pad.latched, 0, __ATOMIC_RELAXED); }
    publish();
    pthread_mutex_unlock(&g_in);
    fprintf(stderr, "m0: pad: input %s\n", on ? "held back for the menu" : "back to the game");
}

static void set_axes(int first, const int16_t *v, int n) { pthread_mutex_lock(&g_in); memcpy(g_axis + first, v, (size_t)n * 2); publish(); pthread_mutex_unlock(&g_in); }

static int32_t on_input(struct android_app *app, AInputEvent *e) {
    (void)app;
    int type = AInputEvent_getType(e), src = AInputEvent_getSource(e);
    if (type == AINPUT_EVENT_TYPE_KEY) {
        int k = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
        if (act != AKEY_EVENT_ACTION_DOWN && act != AKEY_EVENT_ACTION_UP) return 1;
        int down = act == AKEY_EVENT_ACTION_DOWN;
        if (k == AKEYCODE_VOLUME_UP || k == AKEYCODE_VOLUME_DOWN || k == AKEYCODE_VOLUME_MUTE) return 0;   // let the system handle volume
        __atomic_store_n(&m0_pad.connected, 1, __ATOMIC_RELAXED);
        if (k == AKEYCODE_BUTTON_L2) { g_l2key = down; int16_t v = down ? 32767 : 0; set_axes(4, &v, 1); return 1; }
        if (k == AKEYCODE_BUTTON_R2) { g_r2key = down; int16_t v = down ? 32767 : 0; set_axes(5, &v, 1); return 1; }
        if (k >= AKEYCODE_DPAD_UP && k <= AKEYCODE_DPAD_RIGHT) fprintf(stderr, "m0: pad: key %d %s (src=%#x)\n", k, down ? "down" : "up", src);
        int b = map_key(k);
        if (b < 0) return 1;
        pthread_mutex_lock(&g_in);
        if (down) g_keys |= 1u << b; else g_keys &= ~(1u << b);
        publish();
        pthread_mutex_unlock(&g_in);
        return 1;   // handled: BACK must not close the activity
    }
    if (type == AINPUT_EVENT_TYPE_MOTION) {
        if (src & (AINPUT_SOURCE_JOYSTICK | AINPUT_SOURCE_GAMEPAD)) {
            __atomic_store_n(&m0_pad.connected, 1, __ATOMIC_RELAXED);
            float lx = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_X, 0), ly = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_Y, 0);
            float rx = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_Z, 0), ry = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_RZ, 0);
            float lt = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_LTRIGGER, 0), rt = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_RTRIGGER, 0);
            float br = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_BRAKE, 0), gs = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_GAS, 0);
            float hx = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_X, 0), hy = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_Y, 0);
            {   // log each left-stick push with its peak (debug)
                static int last; static float peak; int d = ly < -0.5f ? 1 : ly > 0.5f ? 2 : lx < -0.5f ? 3 : lx > 0.5f ? 4 : 0;
                float m = d == 1 || d == 2 ? (ly < 0 ? -ly : ly) : (lx < 0 ? -lx : lx);
                if (d && d == last && m > peak) peak = m;
                if (d != last) {
                    static const char *nm[] = { "center", "up", "down", "left", "right" };
                    if (last) fprintf(stderr, "m0: pad: left stick %s peak %.2f\n", nm[last], peak);
                    last = d; peak = m;
                }
            }
            (void)stick;   // calibration off: the "stick up" bug was the return-value width in sdl.c
            int16_t v[4] = { ax(lx), ax(ly), ax(rx), ax(ry) }, l2 = trig(lt > br ? lt : br), r2 = trig(rt > gs ? rt : gs);
            g_hat = (hy < -0.5f ? 1u << 11 : 0) | (hy > 0.5f ? 1u << 12 : 0) | (hx < -0.5f ? 1u << 13 : 0) | (hx > 0.5f ? 1u << 14 : 0);
            if (!g_l2key) set_axes(4, &l2, 1);
            if (!g_r2key) set_axes(5, &r2, 1);
            set_axes(0, v, 4);
            return 1;
        }
        if (src & AINPUT_SOURCE_TOUCHSCREEN) {
            int act = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK;
            __atomic_store_n(&m0_pad.touch_x, (int)AMotionEvent_getX(e, 0), __ATOMIC_RELAXED);
            __atomic_store_n(&m0_pad.touch_y, (int)AMotionEvent_getY(e, 0), __ATOMIC_RELAXED);
            __atomic_store_n(&m0_pad.touch_down, act != AMOTION_EVENT_ACTION_UP && act != AMOTION_EVENT_ACTION_CANCEL, __ATOMIC_RELAXED);
            return 1;
        }
    }
    return 0;
}

void android_main(struct android_app *app) {
    app->onAppCmd = on_cmd;
    app->onInputEvent = on_input;
    // the built-in pad exists from the start on handhelds; report it right away so the game opens it at boot
    __atomic_store_n(&m0_pad.connected, 1, __ATOMIC_RELAXED);
    for (;;) {
        int events; struct android_poll_source *src;
        while (ALooper_pollOnce(-1, NULL, &events, (void **)&src) >= 0) {
            if (src) src->process(app, src);
            if (app->destroyRequested) { LOGI("destroy requested"); fflush(stderr); _exit(0); }
        }
    }
}
