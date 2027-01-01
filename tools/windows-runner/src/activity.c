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
#include "windows_vk.h"
#include "wsi.h"

void display_window(int width, int height);
int kd_probe(int argc, char **argv);
void kd_attach_input(ANativeActivity *app, AInputQueue *queue);
void kd_detach_input(ANativeActivity *app, AInputQueue *queue);
void kd_input_focus(ANativeActivity *app, int focused);
void render_pause(int pause);
#ifdef PORT_HUB_I386
// GameActivity terminates the game process on destruction. Retain the VM
// and an activity reference, never the UI thread's JNIEnv, on guest workers.
static JavaVM *dialog_vm;
static jobject dialog_activity;

// The activity owns a persistent Java SurfaceControl for GDI. Convert its
// Surface to a CPU producer independently of the Vulkan presentation path.
ANativeWindow *guest32_gdi_surface(int width,int height)
{
    if (!dialog_vm || !dialog_activity) return NULL;
    JNIEnv *env=NULL;
    jint state=(*dialog_vm)->GetEnv(dialog_vm,(void **)&env,JNI_VERSION_1_6);
    if (state==JNI_EDETACHED) {
        if ((*dialog_vm)->AttachCurrentThread(dialog_vm,&env,NULL)!=JNI_OK) return NULL;
    } else if (state!=JNI_OK) return NULL;
    jclass cls=(*env)->GetObjectClass(env,dialog_activity);
    jmethodID method=cls ? (*env)->GetMethodID(env,cls,"guestGdiSurface","(II)Landroid/view/Surface;") : NULL;
    jobject surface=method ? (*env)->CallObjectMethod(env,dialog_activity,method,width,height) : NULL;
    ANativeWindow *window=surface ? ANativeWindow_fromSurface(env,surface) : NULL;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        fprintf(stderr,"[i386] GDI surface callback failed\n");
    }
    if (surface) (*env)->DeleteLocalRef(env,surface);
    if (cls) (*env)->DeleteLocalRef(env,cls);
    if (state==JNI_EDETACHED) (*dialog_vm)->DetachCurrentThread(dialog_vm);
    return window;
}

// The worker may originate outside ART. Keep local references bounded
// even on already attached threads. The caller owns the returned array.
int32_t *guest32_raster(const uint16_t *text,int count,int height,int flags,int draw)
{
    if (!dialog_vm || !dialog_activity) return NULL;
    JNIEnv *env=NULL;
    jint state=(*dialog_vm)->GetEnv(dialog_vm,(void **)&env,JNI_VERSION_1_6);
    if (state==JNI_EDETACHED) {
        if ((*dialog_vm)->AttachCurrentThread(dialog_vm,&env,NULL)!=JNI_OK) return NULL;
    } else if (state!=JNI_OK) return NULL;
    int32_t *out=NULL;
    if ((*env)->PushLocalFrame(env,4)==JNI_OK) {
        jclass cls=(*env)->GetObjectClass(env,dialog_activity);
        jmethodID method=cls ? (*env)->GetMethodID(env,cls,"guestText","(Ljava/lang/String;III)[I") : NULL;
        jstring str=method ? (*env)->NewString(env,text,count) : NULL;
        jintArray arr=str ? (*env)->CallObjectMethod(env,dialog_activity,method,str,height,flags,draw) : NULL;
        if (!(*env)->ExceptionCheck(env) && arr) {
            jsize n=(*env)->GetArrayLength(env,arr);
            if (n>=5 && n<=4194309) {
                out=malloc((size_t)n*sizeof *out);
                if (out) {
                    (*env)->GetIntArrayRegion(env,arr,0,n,out);
                    if ((*env)->ExceptionCheck(env) || out[0]<0 || out[1]<1 ||
                        (draw==1 && (int64_t)out[0]*out[1]!=n-5) || (draw==2 && count!=n-5)) {
                        free(out);
                        out=NULL;
                    }
                }
            }
        }
        (*env)->PopLocalFrame(env,NULL);
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (state==JNI_EDETACHED) (*dialog_vm)->DetachCurrentThread(dialog_vm);
    return out;
}

#include "dialog_control32.h"

static jstring modal_string32(JNIEnv *env,const uint16_t *s)
{
    int n=0;
    while (s[n]) ++n;
    return (*env)->NewString(env,s,n);
}

static int modal_ui32(JNIEnv *env,const dialog32 *d)
{
    jclass cls=(*env)->GetObjectClass(env,dialog_activity);
    if (!cls) return 0;
    jmethodID method=(*env)->GetMethodID(env,cls,"guestModal",
        "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;[I[Ljava/lang/String;IIII)I");
    if (!method) return 0;
    jclass string=(*env)->FindClass(env,"java/lang/String");
    if (!string) return 0;
    uint16_t body[DIALOG_CONTROLS32*DIALOG_TEXT32+1];
    int n=0,buttons=0,list=-1,focus=-1;
    jint ids[3];
    const uint16_t *labels[3];
    for (int i=0;i<d->count;i++) {
        const control32 *c=d->items+i;
        if (!(c->style&0x10000000)) continue;
        if (d->focus==d->handle+1+i) focus=c->id;
        if (c->kind==128) {
            ids[buttons]=c->id|((c->style&0x08000000) ? 65536 : 0);
            labels[buttons++]=c->text;
        } else if (c->kind==131) list=c->id;
        else {
            if (n) body[n++]='\n';
            for (int j=0;c->text[j];j++) body[n++]=c->text[j];
        }
    }
    body[n]=0;
    jstring title=modal_string32(env,d->title);
    if (!title) return 0;
    jstring message=modal_string32(env,body);
    if (!message) return 0;
    jintArray values=(*env)->NewIntArray(env,buttons);
    if (!values) return 0;
    (*env)->SetIntArrayRegion(env,values,0,buttons,ids);
    if ((*env)->ExceptionCheck(env)) return 0;
    jobjectArray texts=(*env)->NewObjectArray(env,buttons,string,NULL);
    if (!texts) return 0;
    jobjectArray rows=(*env)->NewObjectArray(env,d->rows,string,NULL);
    if (!rows) return 0;
    for (int i=0;i<buttons+d->rows;i++) {
        jstring s=modal_string32(env,i<buttons ? labels[i] : d->strings[i-buttons]);
        if (!s) return 0;
        (*env)->SetObjectArrayElement(env,i<buttons ? texts : rows,i<buttons ? i : i-buttons,s);
        (*env)->DeleteLocalRef(env,s);
        if ((*env)->ExceptionCheck(env)) return 0;
    }
    return (*env)->CallIntMethod(env,dialog_activity,method,title,message,texts,values,rows,d->selection,focus,list,d->owner);
}

// The owner can be on a different guest thread while a modal worker
// waits for Android. Only the UI thread may show or hide an AlertDialog.
int guest32_popup_visibility(uint32_t owner,int visible)
{
    if (!dialog_vm || !dialog_activity) return 1; // Shell has no Android popups.
    JNIEnv *env=NULL;
    jint state=(*dialog_vm)->GetEnv(dialog_vm,(void **)&env,JNI_VERSION_1_6);
    if (state==JNI_EDETACHED) {
        if ((*dialog_vm)->AttachCurrentThread(dialog_vm,&env,NULL)!=JNI_OK) return 0;
    } else if (state!=JNI_OK) return 0;
    jclass cls=(*env)->GetObjectClass(env,dialog_activity);
    jmethodID method=cls ? (*env)->GetMethodID(env,cls,"guestOwnedPopups","(IZ)V") : NULL;
    if (method) (*env)->CallVoidMethod(env,dialog_activity,method,owner,(jboolean)visible);
    int ok=!(*env)->ExceptionCheck(env);
    if (!ok) (*env)->ExceptionClear(env);
    if (cls) (*env)->DeleteLocalRef(env,cls);
    if (state==JNI_EDETACHED) (*dialog_vm)->DetachCurrentThread(dialog_vm);
    return ok && method!=NULL;
}

int guest32_modal(const dialog32 *d,int *selected)
{
    if (!dialog_vm || !dialog_activity) return 0;
    JNIEnv *env=NULL;
    jint state=(*dialog_vm)->GetEnv(dialog_vm,(void **)&env,JNI_VERSION_1_6);
    if (state==JNI_EDETACHED) {
        if ((*dialog_vm)->AttachCurrentThread(dialog_vm,&env,NULL)!=JNI_OK) return 0;
    } else if (state!=JNI_OK) return 0;
    int answer=0;
    if ((*env)->PushLocalFrame(env,16)==JNI_OK) {
        answer=modal_ui32(env,d);
        (*env)->PopLocalFrame(env,NULL);
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        answer=0;
    }
    if (state==JNI_EDETACHED) (*dialog_vm)->DetachCurrentThread(dialog_vm);
    *selected=(answer>>16)-1;
    return answer&65535;
}

int guest32_dialog(const uint16_t *title,int title_len,const uint16_t *text,int text_len,int flags)
{
    if (!dialog_vm || !dialog_activity) return 0;
    JNIEnv *env=NULL;
    jint state=(*dialog_vm)->GetEnv(dialog_vm,(void **)&env,JNI_VERSION_1_6);
    if (state==JNI_EDETACHED) {
        if ((*dialog_vm)->AttachCurrentThread(dialog_vm,&env,NULL)!=JNI_OK) return 0;
    } else if (state!=JNI_OK) return 0;
    int result=0;
    jclass cls=(*env)->GetObjectClass(env,dialog_activity);
    jmethodID method=cls ? (*env)->GetMethodID(env,cls,"guestMessage",
        "(Ljava/lang/String;Ljava/lang/String;I)I") : NULL;
    jstring heading=method ? (*env)->NewString(env,title,title_len) : NULL;
    jstring body=heading ? (*env)->NewString(env,text,text_len) : NULL;
    if (body) result=(*env)->CallIntMethod(env,dialog_activity,method,heading,body,flags);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        result=0;
    }
    if (body) (*env)->DeleteLocalRef(env,body);
    if (heading) (*env)->DeleteLocalRef(env,heading);
    if (cls) (*env)->DeleteLocalRef(env,cls);
    if (state==JNI_EDETACHED) (*dialog_vm)->DetachCurrentThread(dialog_vm);
    return result;
}
#endif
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
    if (chdir(game)) {
        fprintf(stderr, "[kd] no game folder %s\n", game);
        ANativeActivity_finish(app);
        return;
    }
#ifdef PORT_HUB_I386
    dialog_vm=app->vm;
    dialog_activity=(*app->env)->NewGlobalRef(app->env,app->clazz);
#endif
    app->callbacks->onInputQueueCreated = kd_attach_input;
    app->callbacks->onInputQueueDestroyed = kd_detach_input;
    app->callbacks->onWindowFocusChanged = kd_input_focus;
    app->callbacks->onPause = paused_cb;
    app->callbacks->onResume = resumed_cb;
    app->callbacks->onNativeWindowCreated = created;
    app->callbacks->onNativeWindowDestroyed = destroyed;
}
