// The game's activity. GameActivity.java says where everything is: KD_GAME_DIR (the game's files), KD_HOME (saves),
// KD_LOG_FILE, KD_STUB and KD_DXVK_DIR (taken out of the app).
#include <android/native_activity.h>
#include <android/native_window_jni.h>
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <malloc.h>
#include "windows_vk.h"
#include "wsi.h"

void display_window(int width, int height);
int kd_probe(int argc, char **argv);
void kd_attach_input(ANativeActivity *app, AInputQueue *queue);
void kd_detach_input(ANativeActivity *app, AInputQueue *queue);
void kd_input_focus(ANativeActivity *app, int focused);
void render_pause(int pause);
static ANativeWindow *persistent;
static int resumed;
static void paused_cb(ANativeActivity *app) { (void)app; resumed = 0; render_pause(1); }
static void resumed_cb(ANativeActivity *app) { (void)app; resumed = 1; render_pause(0); }
static void *worker(void *arg)
{
    (void)arg;
    char *args[] = {"game", NULL};
    if (!windows_vk_start()) _exit(13);
    int status = kd_probe(1, args);
    fprintf(stderr, "[kd] ended with %d\n", status);
    fflush(NULL);
    _exit(status);
}

// The picture is drawn on a layer of our own, which stays when Android takes the window away (as in the
// Hades runner). Without it (before Android 12) the picture is lost once the game leaves the screen.
static void created(ANativeActivity *app, ANativeWindow *window)
{
    JNIEnv *env = app->env;
    jclass cls = (*env)->GetObjectClass(env, app->clazz);
    jmethodID method = (*env)->GetMethodID(env, cls, "renderSurface", "(II)Landroid/view/Surface;");
    jobject surface = (*env)->CallObjectMethod(env, app->clazz, method,
        ANativeWindow_getWidth(window), ANativeWindow_getHeight(window));
    (*env)->DeleteLocalRef(env, cls);
    if ((*env)->ExceptionCheck(env)) return;
    if (surface) {
        if (!persistent) persistent = ANativeWindow_fromSurface(env, surface);
        (*env)->DeleteLocalRef(env, surface);
    }
    hades_set_window(persistent ? persistent : window);
    if (resumed) render_pause(0);
    fprintf(stderr, "[kd] window %dx%d\n", ANativeWindow_getWidth(window), ANativeWindow_getHeight(window));
    fflush(NULL);
    static int started;
    if (started) return;
    started = 1;
    display_window(ANativeWindow_getWidth(window), ANativeWindow_getHeight(window));
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 8 << 20);
    int error = pthread_create(&thread, &attr, worker, NULL);
    pthread_attr_destroy(&attr);
    if (error) ANativeActivity_finish(app);
    else pthread_detach(thread);
}

static void low_memory(ANativeActivity *app)
{
    (void)app;
    // Only release pages the native allocator already considers free.
    mallopt(M_PURGE, 0);
}

static void destroyed(ANativeActivity *app, ANativeWindow *window)
{
    (void)app; (void)window;
    render_pause(1);
    if (!persistent) hades_set_window(NULL);
}

void ANativeActivity_onCreate(ANativeActivity *app, void *state, size_t size)
{
    (void)state; (void)size;
    const char *log = getenv("KD_LOG_FILE"), *game = getenv("KD_GAME_DIR");
    if (!log || !game || !freopen(log, "w", stderr)) {
        ANativeActivity_finish(app);
        return;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    char cache[PATH_MAX];
    snprintf(cache, sizeof cache, "%s/box64cache", app->internalDataPath);
    setenv("BOX64_DYNACACHE_FOLDER", cache, 0);
    // DXVK otherwise opens its state file beside the EXE on the game thread.
    // The extracted DLLs already have a private, per-app directory.
    const char *dir = getenv("KD_DXVK_DIR");
    if (dir && *dir && !access(dir, W_OK)) setenv("DXVK_STATE_CACHE_PATH", dir, 0);
    if (chdir(game)) {
        fprintf(stderr, "[kd] no game folder %s\n", game);
        ANativeActivity_finish(app);
        return;
    }
    app->callbacks->onInputQueueCreated = kd_attach_input;
    app->callbacks->onInputQueueDestroyed = kd_detach_input;
    app->callbacks->onWindowFocusChanged = kd_input_focus;
    app->callbacks->onLowMemory = low_memory;
    app->callbacks->onPause = paused_cb;
    app->callbacks->onResume = resumed_cb;
    app->callbacks->onNativeWindowCreated = created;
    app->callbacks->onNativeWindowDestroyed = destroyed;
}
