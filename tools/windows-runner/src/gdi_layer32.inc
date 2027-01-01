// A separate child layer avoids binding the Vulkan window to a CPU
// producer. Each submitted buffer remains immutable while Android owns it.
#include <android/native_window.h>
#include <android/hardware_buffer.h>
#include <android/surface_control.h>
#include <stdio.h>

static ANativeWindow *parent;
static ASurfaceControl *layer;
static int showing;

static void remove_layer(void)
{
    if (!layer) return;
    ASurfaceTransaction *tx=ASurfaceTransaction_create();
    ASurfaceTransaction_setVisibility(tx,layer,ASURFACE_TRANSACTION_VISIBILITY_HIDE);
    ASurfaceTransaction_reparent(tx,layer,NULL);
    ASurfaceTransaction_apply(tx);
    ASurfaceTransaction_delete(tx);
    ASurfaceControl_release(layer);
    layer=NULL;
}

static int present_screen(void)
{
    showing=1;
    if (!parent) return 1; // Repost on surface recreation.
    if (!layer) layer=ASurfaceControl_createFromWindow(parent,"PortHub GDI");
    if (!layer) return 0;
    AHardwareBuffer_Desc desc={
        .width=screen.width,.height=screen.height,.layers=1,
        .format=AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM,
        .usage=AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN|AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE
    };
    AHardwareBuffer *buffer=NULL;
    if (AHardwareBuffer_allocate(&desc,&buffer)) return 0;
    AHardwareBuffer_describe(buffer,&desc);
    void *data=NULL;
    if (AHardwareBuffer_lock(buffer,AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN,-1,NULL,&data)) {
        AHardwareBuffer_release(buffer);
        return 0;
    }
    for (int y=0;y<screen.height;y++) {
        const uint8_t *src=pixel(&screen,0,y);
        word *dst=(word *)data+y*desc.stride;
        for (int x=0;x<screen.width;x++) dst[x]=0xff000000u|read_color(src+x*4);
    }
    if (AHardwareBuffer_unlock(buffer,NULL)) { AHardwareBuffer_release(buffer); return 0; }
    ASurfaceTransaction *tx=ASurfaceTransaction_create();
    ASurfaceTransaction_setZOrder(tx,layer,1);
    ASurfaceTransaction_setScale(tx,layer,(float)ANativeWindow_getWidth(parent)/screen.width,
                                (float)ANativeWindow_getHeight(parent)/screen.height);
    ASurfaceTransaction_setBuffer(tx,layer,buffer,-1);
    ASurfaceTransaction_setVisibility(tx,layer,ASURFACE_TRANSACTION_VISIBILITY_SHOW);
    ASurfaceTransaction_apply(tx);
    ASurfaceTransaction_delete(tx);
    AHardwareBuffer_release(buffer);
    static int first;
    if (!first++) fprintf(stderr,"[i386] first GDI surface %dx%d\n",screen.width,screen.height);
    return 1;
}

void guest32_gdi_window(ANativeWindow *window)
{
    pthread_mutex_lock(&graphics_lock);
    remove_layer();
    if (parent) ANativeWindow_release(parent);
    parent=window;
    if (window) {
        ANativeWindow_acquire(window);
        if (showing && screen.bits) present_screen();
    }
    pthread_mutex_unlock(&graphics_lock);
}
