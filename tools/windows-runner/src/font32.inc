// PE32 logical fonts and text state. Accessed under graphics_lock.
// LOGFONT has a 28-byte prefix followed by 32 ANSI bytes or UTF-16 units.
enum { FONT_BASE=0xb000, FONT_COUNT=64, DEFAULT_FONT32=0xb100 };
typedef struct {
    int32_t height,width,angle,orientation,weight;
    uint8_t italic,underline,strike,charset,out,clip,quality,pitch;
    uint16_t face[32];
} logical_font32;
_Static_assert(sizeof(logical_font32)==92,"LOGFONTW");
typedef struct {
    word font,fg,bg,mode,align;
    int32_t x,y;
} text_dc32;
static text_dc32 text_states[MAX_DC+32];
static logical_font32 fonts32[FONT_COUNT];
static logical_font32 default32={.height=-16,.weight=400};
extern int32_t *guest32_raster(const uint16_t *,int,int,int,int);

static text_dc32 *text_state(word id)
{
    if (id>=DC_BASE && id<DC_BASE+MAX_DC) return text_states+(id-DC_BASE);
    if (id>=0x4100 && id<0x4120) return text_states+MAX_DC+(id-0x4100);
    return NULL;
}

static void reset_text32(word id)
{
    *text_state(id)=(text_dc32){.font=DEFAULT_FONT32,.mode=2,.bg=0xffffff};
}

static logical_font32 *font32(word id)
{
    if (id==DEFAULT_FONT32) return &default32;
    unsigned i=id-FONT_BASE;
    return i<FONT_COUNT && fonts32[i].height ? fonts32+i : NULL;
}

static word make_font32(const void *raw,int wide)
{
    if (!raw) return 0;
    logical_font32 f={0};
    memcpy(&f,raw,28);
    if (f.height>512 || f.height< -512 || f.angle || f.orientation) return 0;
    if (!f.height) f.height=-16;
    if (wide) memcpy(f.face,(const uint8_t *)raw+28,64);
    else for (unsigned i=0;i<32;i++) f.face[i]=((const uint8_t *)raw)[28+i];
    f.face[31]=0;
    for (unsigned i=0;i<FONT_COUNT;i++) if (!fonts32[i].height) {
        fonts32[i]=f;
        return FONT_BASE+i;
    }
    return 0;
}

static word font_object32(logical_font32 *f,const word *a,int wide)
{
    unsigned len=wide ? 92 : 60;
    if (!a[2]) return len;
    if ((int32_t)a[1]<=0) return 0;
    if (a[1]<len) len=a[1];
    uint8_t data[92];
    memcpy(data,f,sizeof data);
    if (!wide) for (int i=0;i<32;i++) data[28+i]=f->face[i]>255 ? '?' : f->face[i];
    memcpy((void *)(uintptr_t)a[2],data,len);
    return len;
}

static int32_t *raster32(logical_font32 *f,const void *str,int count,int wide,int draw)
{
    if (count<0 || count>16384 || (!str && count)) return NULL;
    uint16_t *text=calloc(count+1,sizeof *text);
    if (!text) return NULL;
    if (wide && count) memcpy(text,str,count*2);
    else for (int i=0;i<count;i++) text[i]=((const uint8_t *)str)[i];
    int flags=(f->weight>=600) | (!!f->italic<<1) | (!!f->underline<<2) | (!!f->strike<<3);
    if ((f->pitch&3)==1 || (f->pitch&0xf0)==0x30) flags|=16;
    else if ((f->pitch&0xf0)==0x10) flags|=32;
    int32_t *r=guest32_raster(text,count,f->height,flags,draw);
    free(text);
    return r;
}

static word metrics32(logical_font32 *f,void *out,int wide)
{
    if (!out) return 0;
    int32_t *r=raster32(f,NULL,0,1,0);
    if (!r) return 0;
    // TEXTMETRICA and W share eleven LONGs. Character fields differ in width.
    int32_t data[15]={r[1],r[2],r[1]-r[2],0,0,r[3],r[4],f->weight,0,96,96};
    free(r);
    uint8_t *p=(uint8_t *)data+44;
    for (int i=0;i<4;i++) p[i*(wide ? 2 : 1)]=(uint8_t[]){32,255,'?',32}[i];
    p+=wide ? 8 : 4;
    p[0]=f->italic; p[1]=f->underline; p[2]=f->strike;
    p[3]=(f->pitch&0xf0)|4|((f->pitch&3)!=1); p[4]=f->charset;
    memcpy(out,data,wide ? 60 : 56);
    return 1;
}

static bitmap *drawing_target(word);
static bitmap screen;
static int dirty;

// Compose Android coverage into guest BGR/BGRX pixels. Clip before
// converting to row offsets, including when the origin is negative.
static void paint_run32(bitmap *b,const int32_t *r,int64_t x,int64_t y,
                        const int32_t *clip,const text_dc32 *t,int fill)
{
    int64_t left=0,top=0,right=b->width,bottom=b->height;
    if (clip) {
        if (clip[0]>left) left=clip[0];
        if (clip[1]>top) top=clip[1];
        if (clip[2]<right) right=clip[2];
        if (clip[3]<bottom) bottom=clip[3];
    }
    if (!fill) {
        if (x>left) left=x;
        if (y>top) top=y;
        if (x+r[0]<right) right=x+r[0];
        if (y+r[1]<bottom) bottom=y+r[1];
    }
    if (right<=left || bottom<=top) return;
    for (int64_t j=top;j<bottom;j++) {
        uint8_t *dst=pixel(b,left,j);
        for (int64_t i=left;i<right;i++,dst+=b->bytes) {
            if (fill) { write_color(dst,b->bytes,t->bg); continue; }
            unsigned alpha=(word)r[5+(j-y)*r[0]+i-x]>>24;
            if (!alpha && t->mode==1) continue;
            word bg=t->mode==1 ? read_color(dst) : t->bg;
            for (int k=0;k<3;k++) {
                unsigned shift=16-8*k;
                dst[k]=(((t->fg>>shift)&255)*alpha+((bg>>shift)&255)*(255-alpha)+127)/255;
            }
        }
    }
}

static word draw_run32(const char *name,const word *a,text_dc32 *t,logical_font32 *f,int wide)
{
    int format=name[0]=='D',ext=name[0]=='E';
    int64_t x=(int32_t)a[1],y=(int32_t)a[2];
    word flags=format ? a[4] : ext ? a[3] : 0;
    int32_t *rect=format ? (void *)(uintptr_t)a[3] : ext ? (void *)(uintptr_t)a[4] : NULL;
    const void *s=(void *)(uintptr_t)a[format ? 1 : ext ? 5 : 3];
    int count=a[format ? 2 : ext ? 6 : 4];
    int measure=format && (flags&0x400);
    // Single-line DrawText with literal text. Reject custom advances,
    // glyph indices and multiline formatting instead of guessing widths.
    if (ext && ((flags&~6u) || (flags && !rect) || a[7])) return 0;
    if (format) {
        if (!rect || !s || (flags&~0xd2fu)) return 0;
        if (count==-1) {
            count=0;
            while (count<16384 && (wide ? ((const uint16_t *)s)[count] : ((const uint8_t *)s)[count])) ++count;
        }
    }
    int32_t *r=raster32(f,s,count,wide,!measure);
    if (!r) return 0;
    word result=format ? r[1] : 1;
    if (measure) {
        rect[2]=(word)rect[0]+r[0];
        rect[3]=(word)rect[1]+r[1];
        free(r);
        return result;
    }
    bitmap *b=drawing_target(a[0]);
    if (!b) { free(r); return 0; }
    const int32_t *clip=NULL;
    if (format) {
        x=rect[0]; y=rect[1];
        int64_t dx=(int64_t)rect[2]-x-r[0],dy=(int64_t)rect[3]-y-r[1];
        if (flags&1) x+=dx/2;
        else if (flags&2) x+=dx;
        if (flags&4) y+=dy/2;
        else if (flags&8) y+=dy;
        if (!(flags&0x100)) clip=rect;
    } else {
        if (t->align&1) { x=t->x; y=t->y; t->x=(word)t->x+r[0]; }
        if ((t->align&6)==6) x-=r[0]/2;
        else if (t->align&2) x-=r[0];
        if ((t->align&24)==24) y-=r[2];
        else if (t->align&8) y-=r[1];
        if (flags&2) paint_run32(b,r,0,0,rect,t,1);
        if (flags&4) clip=rect;
    }
    paint_run32(b,r,x,y,clip,t,0);
    if (b==&screen) dirty=1;
    free(r);
    return result;
}

static word text_request32(const char *name,const word *a,text_dc32 *t)
{
    logical_font32 *f=font32(t->font);
    if (!f) return 0;
    int wide=name[strlen(name)-1]=='W';
    if (strstr(name,"TextOut") || !strncmp(name,"DrawText",8)) return draw_run32(name,a,t,f,wide);
    if (!strncmp(name,"GetTextMetrics",14)) return metrics32(f,(void *)(uintptr_t)a[1],wide);
    if (!strncmp(name,"GetTextExtentPoint32",20)) {
        if (!a[3]) return 0;
        int32_t *r=raster32(f,(void *)(uintptr_t)a[1],a[2],wide,0);
        if (!r) return 0;
        memcpy((void *)(uintptr_t)a[3],r,8);
        free(r);
        return 1;
    }
    if (!strcmp(name,"MoveToEx")) {
        if (a[3]) memcpy((void *)(uintptr_t)a[3],(int32_t[]){t->x,t->y},8);
        t->x=a[1]; t->y=a[2];
        return 1;
    }
    if (!strcmp(name,"SetMapMode")) return a[1]==1 ? 1 : 0; // MM_TEXT
    if (!strcmp(name,"SetBkMode") && a[1]!=1 && a[1]!=2) return 0;
    word *field=!strcmp(name,"SetTextColor") ? &t->fg :
                !strcmp(name,"SetBkColor") ? &t->bg :
                !strcmp(name,"SetBkMode") ? &t->mode :
                !strcmp(name,"SetTextAlign") ? &t->align : NULL;
    if (field) {
        word prev=*field;
        *field=a[1];
        return prev;
    }
    return 0;
}
