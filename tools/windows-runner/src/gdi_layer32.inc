// NativeActivity's own window does not always carry a parent handle.
// Use the activity's independent, root-attached GDI Surface instead.
#include <android/native_window.h>
#include <stdio.h>

extern ANativeWindow *guest32_gdi_surface(int,int);
static ANativeWindow *gdi_window;
static int buffer_width,buffer_height;

static void remove_layer(void)
{
    if (!gdi_window) return;
    ANativeWindow_release(gdi_window);
    gdi_window=NULL;
    guest32_gdi_surface(0,0);
}

static int present_screen(void)
{
    if (!gdi_window || buffer_width!=screen.width || buffer_height!=screen.height) {
        if (gdi_window) ANativeWindow_release(gdi_window);
        gdi_window=guest32_gdi_surface(screen.width,screen.height);
        if (!gdi_window) {
            fprintf(stderr,"[i386] no root-attached GDI surface\n");
            return 0;
        }
        buffer_width=screen.width;
        buffer_height=screen.height;
    }
    ANativeWindow_Buffer buffer;
    int status=ANativeWindow_lock(gdi_window,&buffer,NULL);
    if (status) {
        fprintf(stderr,"[i386] GDI surface lock %d\n",status);
        remove_layer();
        return 0;
    }
    int valid=buffer.width==screen.width && buffer.height==screen.height &&
        buffer.stride>=buffer.width && buffer.bits &&
        (buffer.format==WINDOW_FORMAT_RGBA_8888 || buffer.format==WINDOW_FORMAT_RGBX_8888);
    if (valid) for (int y=0;y<screen.height;y++) {
        const uint8_t *src=pixel(&screen,0,y);
        word *dst=(word *)buffer.bits+(size_t)y*buffer.stride;
        for (int x=0;x<screen.width;x++) dst[x]=0xff000000u|read_color(src+x*4);
    }
    status=ANativeWindow_unlockAndPost(gdi_window);
    if (!valid || status) {
        fprintf(stderr,"[i386] invalid GDI surface or post failure %d\n",status);
        remove_layer();
        return 0;
    }
    if (!showing) fprintf(stderr,"[i386] GDI posted %dx%d\n",screen.width,screen.height);
    showing=1;
    return 1;
}
