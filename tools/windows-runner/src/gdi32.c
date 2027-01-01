// Software GDI for the PE32 runner. Handles index native metadata, while
// only DIB sections expose pixel storage to the guest.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

typedef uint32_t word;
extern void *guest32_low(word,size_t);
extern void guest32_unmap(void *,size_t);
extern word user32_guest(const char *,const word *);

enum { DC_BASE=0x8100, BITMAP_BASE=0x9000, STOCK=0x8000, MAX_DC=128, MAX_BITMAP=512 };
typedef struct {
    int32_t width,height;
    unsigned stride,bytes;
    int top_down,dib,selected;
    uint8_t *bits;
    int mono;
} bitmap;
typedef struct {
    word selected,mode;
    bitmap single;
    uint8_t pixel[4];
} memory_dc;
static bitmap images[MAX_BITMAP];
static memory_dc dcs[MAX_DC];
static pthread_mutex_t graphics_lock=PTHREAD_MUTEX_INITIALIZER;

static memory_dc *find_dc(word id)
{
    unsigned i=id-DC_BASE;
    return i<MAX_DC && dcs[i].selected ? dcs+i : NULL;
}

int guest32_gdi_memory_dc(word id)
{
    pthread_mutex_lock(&graphics_lock);
    int valid=find_dc(id)!=NULL;
    pthread_mutex_unlock(&graphics_lock);
    return valid;
}

static bitmap *find_image(word id)
{
    unsigned i=id-BITMAP_BASE;
    return i<MAX_BITMAP && images[i].bits ? images+i : NULL;
}

static int display_dc(word id)
{
    return id>=0x4100 && id<0x4120 && user32_guest("GetDeviceCaps",(word[]){id,12});
}

static bitmap *selected_image(word id)
{
    memory_dc *dc=find_dc(id);
    if (!dc) return NULL;
    return dc->selected==STOCK ? &dc->single : find_image(dc->selected);
}

static word new_image(int32_t width,int32_t height,unsigned bytes,int dib)
{
    if (width<1 || width>8192 || !height || height < -8192 || height>8192) return 0;
    unsigned i=0;
    while (i<MAX_BITMAP && images[i].bits) ++i;
    if (i==MAX_BITMAP) return 0;
    int rows=height<0 ? -height : height;
    unsigned stride=(width*bytes+3u)&~3u;
    size_t size=(size_t)stride*rows;
    void *bits=dib ? guest32_low(0x38000000,size) : calloc(1,size);
    if (!bits) return 0;
    images[i]=(bitmap){width,rows,stride,bytes,height<0,dib,0,bits};
    return BITMAP_BASE+i;
}

static uint8_t *pixel(bitmap *b,int x,int y)
{
    return b->bits+(b->top_down ? y : b->height-1-y)*b->stride+x*b->bytes;
}

// COLORREF stores red in the low byte. RGB DIB rows are BGR or BGRX.
static word read_color(const uint8_t *p)
{
    return p[2]|((word)p[1]<<8)|((word)p[0]<<16);
}

static void write_color(uint8_t *p,unsigned bytes,word c)
{
    p[0]=c>>16; p[1]=c>>8; p[2]=c;
    if (bytes==4) p[3]=0;
}

typedef struct {
    word size;
    int32_t width,height;
    uint16_t planes,bpp;
    word compression,length,xppm,yppm,colors,important;
} info32;
_Static_assert(sizeof(info32)==40,"BITMAPINFOHEADER");

// The guest ABI has 32-bit pointers even on arm64. Only a DIB section
// exposes its pixels. A device-dependent bitmap stays private to the host.
static word bitmap_object(const word *a)
{
    bitmap *b=find_image(a[0]);
    if (!b) return 0;
    if (!a[2]) return 24;
    if ((int32_t)a[1]<24) return 0;
    word data[21]={0,b->width,b->height,b->stride,1u|(b->bytes*8u<<16),0};
    if (b->mono) { data[3]=((b->width+15)/16)*2; data[4]=0x10001; }
    word size=24;
    if (b->dib) {
        data[5]=(word)(uintptr_t)b->bits;
        if (a[1]>=sizeof data) {
            info32 info={sizeof info,b->width,b->height,1,b->bytes*8,0,b->stride*b->height};
            memcpy(data+6,&info,sizeof info);
            size=sizeof data;
        }
    }
    memcpy((void *)(uintptr_t)a[2],data,size);
    return size;
}

static word get_dib(const word *a)
{
    bitmap *b=find_image(a[1]);
    info32 *out=(void *)(uintptr_t)a[5];
    if (!b || !out || out->size<40 || a[6] || (!find_dc(a[0]) && !display_dc(a[0]))) return 0;
    if (!a[4]) {
        *out=(info32){.size=40,.width=b->width,.height=b->height,.planes=1,
            .bpp=b->bytes*8,.length=b->stride*b->height};
        return 1;
    }
    if (out->width!=b->width || (out->height!=b->height && out->height!=-b->height) ||
        (out->bpp!=24 && out->bpp!=32) || out->compression || out->planes!=1 ||
        a[2]>=(word)b->height) return 0;
    unsigned count=b->height-a[2];
    if (count>a[3]) count=a[3];
    unsigned bytes=out->bpp/8,stride=(b->width*bytes+3u)&~3u;
    uint8_t *dst=(void *)(uintptr_t)a[4];
    for (unsigned j=0;j<count;j++,dst+=stride) {
        int y=out->height<0 ? a[2]+j : b->height-1-a[2]-j;
        const uint8_t *src=pixel(b,0,y);
        for (int x=0;x<b->width;x++)
            write_color(dst+x*bytes,bytes,read_color(src+x*b->bytes));
        memset(dst+b->width*bytes,0,stride-b->width*bytes);
    }
    out->length=stride*b->height;
    return count;
}

#include "font32.inc"

static struct { word width,height,mode; } output[32];
#include "state32.inc"
static _Atomic int showing;
#ifdef _WIN32
int guest32_gdi_visible(void) { return showing; }
static int present_screen(void) { showing=1; return 1; }
static void remove_layer(void) {}
#else
#include "gdi_layer32.inc"
#endif

void guest32_gdi_hide(void)
{
    pthread_mutex_lock(&graphics_lock);
    showing=dirty=0;
    remove_layer();
    free(screen.bits);
    screen=(bitmap){0};
    pthread_mutex_unlock(&graphics_lock);
}

// A video can begin after D3D has already presented a splash screen.
// Avoid taking the GDI mutex on ordinary 3D frames.
void guest32_gdi_after_present(void)
{
    if (showing) guest32_gdi_hide();
}

void guest32_gdi_context(word id,word width,word height,int release)
{
    unsigned i=id-0x4100;
    if (i>=32) return;
    pthread_mutex_lock(&graphics_lock);
    if (release && dirty && screen.bits) dirty=!present_screen();
    histories[MAX_DC+i].depth=0;
    reset_text32(id);
    output[i].width=width;
    output[i].height=height;
    output[i].mode=release ? 0 : 1;
    pthread_mutex_unlock(&graphics_lock);
}

static bitmap *drawing_target(word id)
{
    bitmap *b=selected_image(id);
    if (b || !display_dc(id)) return b;
    unsigned slot=id-0x4100;
    word w=output[slot].width,h=output[slot].height;
    if (!w || !h) {
        w=user32_guest("GetDeviceCaps",(word[]){id,8});
        h=user32_guest("GetDeviceCaps",(word[]){id,10});
    }
    if (!w || !h || w>8192 || h>8192) return NULL;
    if (w!=(word)screen.width || h!=(word)screen.height) {
        uint8_t *bits=calloc(w*h,4);
        if (!bits) return NULL;
        free(screen.bits);
        screen=(bitmap){(int)w,(int)h,w*4,4,1,0,0,bits};
        dirty=0;
    }
    return &screen;
}

// Map each destination pixel back into the source rectangle. Calculate
// offsets from the original origin so clipping does not shift the image.
static int stretch(const word *a)
{
    bitmap *src=drawing_target(a[5]),*dst=drawing_target(a[0]);
    int32_t dx=a[1],dy=a[2],dw=a[3],dh=a[4],sx=a[6],sy=a[7],sw=a[8],sh=a[9];
    if (!src || !dst || a[10]!=0x00cc0020 || !sw || !sh || !dw || !dh) return 0;
    text_dc32 *to=text_state(a[0]),*from=text_state(a[5]);
    dx=a[1]+to->vx; dy=a[2]+to->vy;
    sx=a[6]+from->vx; sy=a[7]+from->vy;
    int64_t x0=dx,x1=x0+dw,y0=dy,y1=y0+dh;
    if (dw<0) { x0=x1; x1=dx; }
    if (dh<0) { y0=y1; y1=dy; }
    if (x0<0) x0=0;
    if (y0<0) y0=0;
    if (x1>dst->width) x1=dst->width;
    if (y1>dst->height) y1=dst->height;
    if (x0>=x1 || y0>=y1) return 1;
    bitmap copy=*src;
    if (src==dst) {
        size_t size=src->height*src->stride;
        copy.bits=malloc(size);
        if (!copy.bits) return 0;
        memcpy(copy.bits,src->bits,size);
        src=&copy;
    }
    int64_t scale_w=llabs(sw),scale_h=llabs(sh);
    int cols[8192];
    for (int64_t x=x0;x<x1;x++) {
        int64_t offset=(dw>0 ? x-dx : dx-1ll-x)*scale_w/llabs(dw);
        int64_t col=sw>0 ? sx+offset : sx-1ll-offset;
        cols[x]=col>=0 && col<src->width ? (int)col : -1;
    }
    for (int64_t y=y0;y<y1;y++) {
        int64_t offset=(dh>0 ? y-dy : dy-1ll-y)*scale_h/llabs(dh);
        int64_t row=sh>0 ? sy+offset : sy-1ll-offset;
        if (row<0 || row>=src->height) continue;
        const uint8_t *in=pixel(src,0,row);
        uint8_t *out=pixel(dst,x0,y);
        for (int x=x0;x<x1;x++,out+=dst->bytes) {
            if (cols[x]>=0) write_color(out,dst->bytes,read_color(in+cols[x]*src->bytes));
        }
    }
    if (src==&copy) free(copy.bits);
    if (dst==&screen) {
        dirty=!present_screen();
        return !dirty;
    }
    return 1;
}

#include "bitmap32.inc"
// Classic guest palette in COLORREF order. System brush handles borrow
// these entries for the lifetime of the process and are never heap objects.
enum { SYS_BRUSH32=0xc100 };
static const word colors32[]={
    0xc8c8c8,0x000000,0x800000,0x808080,0xf0f0f0,0xffffff,0x646464,0x000000,
    0x000000,0xffffff,0xb4b4b4,0xf4f7fc,0xababab,0xd77800,0xffffff,0xf0f0f0,
    0xa0a0a0,0x6d6d6d,0x000000,0xd8e4f8,0xffffff,0x696969,0xe3e3e3,0x000000,
    0xe1ffff,0x000000,0xcc6600,0xe4b98b,0xf2e4d7,0xd77800,0xf0f0f0
};
static int color_index32(word index)
{
    return index<sizeof colors32/sizeof colors32[0] && index!=25;
}

static word fill_rect32(const word *a)
{
    word index=a[2]-(a[2]>=SYS_BRUSH32 ? SYS_BRUSH32 : 1);
    const int32_t *rect=(void *)(uintptr_t)a[1];
    if (!rect || !color_index32(index)) return 0;
    bitmap *b=drawing_target(a[0]);
    if (!b) return 0;
    text_dc32 fill=*text_state(a[0]);
    fill.bg=colors32[index];
    int32_t mapped[4];
    for (int i=0;i<4;i++) {
        int64_t value=(int64_t)rect[i]+((i&1) ? fill.vy : fill.vx);
        mapped[i]=value<0 ? 0 : value>8192 ? 8192 : value;
    }
    paint_run32(b,NULL,0,0,mapped,&fill,1);
    if (b==&screen) dirty=1;
    return 1;
}

// Scroll only the overlap. Reverse the row traversal for a downward
// move and use memmove within rows. USER32 invalidates exposed pixels.
word guest32_scroll(const word *a)
{
    pthread_mutex_lock(&graphics_lock);
    bitmap *b=&screen;
    int64_t dx=(int32_t)a[1],dy=(int32_t)a[2];
    int64_t l=0,t=0,r=b->width,bottom=b->height;
    for (int i=3;i<=4;i++) if (a[i]) {
        const int32_t *rect=(void *)(uintptr_t)a[i];
        if (l<rect[0]) l=rect[0];
        if (t<rect[1]) t=rect[1];
        if (r>rect[2]) r=rect[2];
        if (bottom>rect[3]) bottom=rect[3];
    }
    if (dx>0) l+=dx; else r+=dx;
    if (dy>0) t+=dy; else bottom+=dy;
    if (b->bits && r>l && bottom>t) {
        for (int64_t row=0;row<bottom-t;row++) {
            int y=dy>0 ? bottom-1-row : t+row;
            memmove(pixel(b,l,y),pixel(b,l-dx,y-dy),(r-l)*4);
        }
        dirty=!present_screen();
    }
    pthread_mutex_unlock(&graphics_lock);
    return 1;
}

static word graphics_request(const char *name,const word *a)
{
    if (!strcmp(name,"GetSysColor")) return color_index32(a[0]) ? colors32[a[0]] : 0;
    if (!strcmp(name,"GetSysColorBrush")) return color_index32(a[0]) ? SYS_BRUSH32+a[0] : 0;
    if (!strcmp(name,"FillRect")) return fill_rect32(a);
    if (!strcmp(name,"CreateBitmap")) return create_bitmap32(a);
    if (!strcmp(name,"Escape")) {
        // No printer or display driver escape codes on an Android surface.
        if (a[1]!=8) fprintf(stderr,"[i386] unsupported GDI Escape %u\n",a[1]);
        return 0;
    }
    if (!strcmp(name,"TranslateCharsetInfo")) return charset32(a);
    if (!strcmp(name,"StretchBlt")) return stretch(a);
    if (!strcmp(name,"CreateCompatibleDC")) {
        if (a[0] && !find_dc(a[0]) && !display_dc(a[0])) return 0;
        for (unsigned i=0;i<MAX_DC;i++) if (!dcs[i].selected) {
            memory_dc *dc=dcs+i;
            *dc=(memory_dc){.selected=STOCK,.mode=1};
            dc->single=(bitmap){1,1,4,4,1,0,1,dc->pixel};
            reset_text32(DC_BASE+i);
            return DC_BASE+i;
        }
        return 0;
    }
    if (!strncmp(name,"CreateFontIndirect",18))
        return make_font32((void *)(uintptr_t)a[0],name[18]=='W');
    if (!strcmp(name,"GetStockObject"))
        return (a[0]>=10 && a[0]<=14) || a[0]==16 || a[0]==17 ? DEFAULT_FONT32 : 0;
    if (!strcmp(name,"DeleteObject")) {
        if (color_index32(a[0]-SYS_BRUSH32)) return 1;
        if (a[0] && saved_object32(a[0],0)) return 0;
        logical_font32 *f=font32(a[0]);
        if (f) {
            if (f==&default32) return 1;
            for (unsigned i=0;i<MAX_DC+32;i++) if (text_states[i].font==a[0]) return 0;
            *f=(logical_font32){0};
            return 1;
        }
        bitmap *b=find_image(a[0]);
        if (!b || b->selected) return 0;
        if (b->dib) guest32_unmap(b->bits,b->height*b->stride);
        else free(b->bits);
        *b=(bitmap){0};
        return 1;
    }
    memory_dc *dc=find_dc(a[0]);
    if (!strcmp(name,"GetObjectA") || !strcmp(name,"GetObjectW")) {
        logical_font32 *f=font32(a[0]);
        if (color_index32(a[0]-SYS_BRUSH32)) {
            if (!a[2]) return 12;
            if ((int32_t)a[1]<12) return 0;
            memcpy((void *)(uintptr_t)a[2],(word[]){0,colors32[a[0]-SYS_BRUSH32],0},12);
            return 12;
        }
        return f ? font_object32(f,a,name[9]=='W') : bitmap_object(a);
    }
    text_dc32 *t=text_state(a[0]);
    if (t && (dc || display_dc(a[0]))) {
        if (!strcmp(name,"SaveDC") || !strcmp(name,"RestoreDC"))
            return checkpoint32(a,name[0]=='S',dc,t);
        if (strstr(name,"Viewport") || strstr(name,"WindowExtEx")) return viewport32(name,a,t);
        if (!strcmp(name,"GetClipBox") || strstr(name,"Visible")) return visibility32(name,a,t);
        if (!strcmp(name,"SelectObject") && font32(a[1])) {
            word old=t->font;
            t->font=a[1];
            return old;
        }
        if (!strcmp(name,"GetCurrentObject") && a[1]==6) return t->font;
        if (!strcmp(name,"GrayStringA") || !strcmp(name,"GetFontLanguageInfo") || !strncmp(name,"GetGlyphOutline",15) || !strncmp(name,"GetCharacterPlacement",21) ||
            strstr(name,"Text") || !strncmp(name,"SetBk",5) ||
            !strcmp(name,"MoveToEx") || !strcmp(name,"SetMapMode")) return text_request32(name,a,t);
    }
    if (!strcmp(name,"GetCurrentObject")) return dc && a[1]==7 ? dc->selected : 0;
    if (!strcmp(name,"DeleteDC")) {
        if (!dc) return 0;
        bitmap *b=find_image(dc->selected);
        if (b) b->selected=0;
        histories[a[0]-DC_BASE].depth=0;
        reset_text32(a[0]);
        dc->selected=0;
        return 1;
    }
    if (!strcmp(name,"CreateDIBSection")) {
        const info32 *info=(void *)(uintptr_t)a[1];
        word *out=(void *)(uintptr_t)a[3];
        if (!out) return 0;
        *out=0;
        if (!info || info->size<40 || info->compression || info->planes!=1 ||
            (info->bpp!=24 && info->bpp!=32) || a[2] || a[4] || a[5] ||
            (a[0] && !dc && !display_dc(a[0]))) return 0;
        word id=new_image(info->width,info->height,info->bpp/8,1);
        if (id) *out=(uintptr_t)find_image(id)->bits;
        return id;
    }
    if (!strcmp(name,"CreateCompatibleBitmap")) {
        if ((!dc && !display_dc(a[0])) || a[2]>8192) return 0;
        bitmap *source=selected_image(a[0]);
        return new_image(a[1],a[2],source ? source->bytes : 4,0);
    }
    if (!strcmp(name,"GetDIBits")) return get_dib(a);
    if (!strcmp(name,"SelectObject")) {
        bitmap *b=find_image(a[1]);
        if (!dc || (a[1]!=STOCK && (!b || saved_object32(a[1],a[0]) || (b->selected && dc->selected!=a[1])))) return 0;
        word prior=dc->selected;
        bitmap *old=find_image(prior);
        if (old) old->selected=0;
        dc->selected=a[1];
        if (b) b->selected=1;
        return prior;
    }
    if (!strcmp(name,"SetStretchBltMode")) {
        if ((!dc && !display_dc(a[0])) || !a[1] || a[1]>4) return 0;
        word *mode=dc ? &dc->mode : &output[a[0]-0x4100].mode;
        word prior=*mode;
        *mode=a[1];
        return prior;
    }
    bitmap *b=drawing_target(a[0]);
    if (!b || !t) return UINT32_MAX;
    word x=a[1]+t->vx,y=a[2]+t->vy;
    if (x>=(word)b->width || y>=(word)b->height) return UINT32_MAX;
    uint8_t *p=pixel(b,x,y);
    if (!strcmp(name,"SetPixel")) {
        write_color(p,b->bytes,a[3]);
        if (b==&screen) dirty=1;
    }
    return read_color(p);
}

extern const uint8_t *guest32_resource(word,word,word,word *);

static word load_string32(const word *a,int wide)
{
    if (!a[2] || (int32_t)a[3]<0 || (!wide && !a[3])) return 0;
    word length;
    const uint8_t *p=guest32_resource(a[0],6,1+((a[1]&65535)>>4),&length);
    if (!p) return 0;
    for (unsigned i=0;i<16;i++) {
        if (length<2) return 0;
        word n=p[0]|(p[1]<<8);
        p+=2; length-=2;
        if (n>length/2) return 0;
        if (i==(a[1]&15)) {
            if (!a[3]) {
                *(word *)(uintptr_t)a[2]=(word)(uintptr_t)p;
                return n;
            }
            if (n>=a[3]) n=a[3]-1;
            uint8_t *dst=(void *)(uintptr_t)a[2];
            if (wide) {
                memcpy(dst,p,2*n);
                memset(dst+2*n,0,2);
            } else {
                for (word j=0;j<n;j++) {
                    word c=p[2*j]|(p[2*j+1]<<8);
                    if (c<128 || (c>=160 && c<=255)) dst[j]=c;
                    else {
                        dst[j]='?';
                        for (unsigned k=128;k<160;k++) if (ansi32(k)==c) { dst[j]=k; break; }
                    }
                }
                dst[n]=0;
            }
            return n;
        }
        p+=2*n; length-=2*n;
    }
    return 0;
}

word guest32_gdi(const char *name,const word *a)
{
    if (!strncmp(name,"LoadBitmap",10)) {
        word length;
        const uint8_t *data=guest32_resource(a[0],2,a[1],&length);
        if (!data) return 0;
        pthread_mutex_lock(&graphics_lock);
        word id=resource_bitmap32(data,length);
        pthread_mutex_unlock(&graphics_lock);
        return id;
    }
    if (!strncmp(name,"LoadString",10)) return load_string32(a,name[10]=='W');
    pthread_mutex_lock(&graphics_lock);
    word result=graphics_request(name,a);
    pthread_mutex_unlock(&graphics_lock);
    return result;
}
