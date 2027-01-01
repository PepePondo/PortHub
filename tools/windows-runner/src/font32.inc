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
    int32_t x,y,vx,vy;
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

// Windows-1252 is the supported single-byte charset. The signature
// records Basic Latin and the Latin-1 code page only.
static word charset32(const word *a)
{
    if (!a[1]) return 0;
    if (a[2]==1) {
        if (a[0]!=0) return 0;
    } else if (a[2]==2) {
        if (a[0]!=1252) return 0;
    } else if (a[2]==3) {
        if (!a[0] || !(*(const word *)(uintptr_t)a[0]&1)) return 0;
    } else return 0;
    word out[8]={0,1252,1,0,0,0,1,0};
    memcpy((void *)(uintptr_t)a[1],out,sizeof out);
    return 1;
}

static uint16_t ansi32(uint8_t c)
{
    static const uint16_t high[32]={
        0x20ac,129,0x201a,0x192,0x201e,0x2026,0x2020,0x2021,
        0x2c6,0x2030,0x160,0x2039,0x152,141,0x17d,143,
        144,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
        0x2dc,0x2122,0x161,0x203a,0x153,157,0x17e,0x178
    };
    return c>=128 && c<160 ? high[c-128] : c;
}

static int32_t *raster32(logical_font32 *f,const void *str,int count,int wide,int draw)
{
    if (count<0 || count>16384 || (!str && count)) return NULL;
    uint16_t *text=calloc(count+1,sizeof *text);
    if (!text) return NULL;
    if (wide && count) memcpy(text,str,count*2);
    else for (int i=0;i<count;i++) text[i]=ansi32(((const uint8_t *)str)[i]);
    int flags=(f->weight>=600) | (!!f->italic<<1) | (!!f->underline<<2) | (!!f->strike<<3);
    if ((f->pitch&3)==1 || (f->pitch&0xf0)==0x30) flags|=16;
    else if ((f->pitch&0xf0)==0x10) flags|=32;
    int32_t *r=guest32_raster(text,count,f->height,flags,draw);
    free(text);
    return r;
}

// Simple left-to-right runs use BMP code units as private glyph handles.
// GetGlyphOutline and ETO_GLYPH_INDEX consume the same handles. No Android
// font file or platform-specific glyph index crosses the guest boundary.
static word placement32(logical_font32 *f,const word *a,int wide)
{
    word *g=(void *)(uintptr_t)a[4]; // GCP_RESULTS32
    int n=a[2];
    if (!a[1] || n<=0 || n>4096 || (a[5]&~0x18u) || (g && g[0]!=36)) return 0;
    if (g && g[7]<(word)n) n=g[7];
    if (!n) return 0;
    uint16_t *s=calloc(n,sizeof *s);
    if (!s) return 0;
    for (int i=0;i<n;i++) {
        s[i]=wide ? ((const uint16_t *)(uintptr_t)a[1])[i] : ansi32(((const uint8_t *)(uintptr_t)a[1])[i]);
        if (s[i]>=0xd800 && s[i]<=0xdfff) { free(s); return 0; }
    }
    int32_t *r=raster32(f,s,n,1,2);
    if (!r) { free(s); return 0; }
    if (g) {
        if (g[1]) memmove((void *)(uintptr_t)g[1],(void *)(uintptr_t)a[1],n*(wide ? 2 : 1));
        if (g[6]) memcpy((void *)(uintptr_t)g[6],s,n*2);
        int pos=0;
        for (int i=0;i<n;i++) {
            if (g[2]) ((word *)(uintptr_t)g[2])[i]=i;
            if (g[3]) ((int32_t *)(uintptr_t)g[3])[i]=r[5+i];
            if (g[4]) ((int32_t *)(uintptr_t)g[4])[i]=pos;
            if (g[5]) ((uint8_t *)(uintptr_t)g[5])[i]=1; // GCPCLASS_LATIN
            pos+=r[5+i];
        }
        g[7]=n;
        g[8]=n;
    }
    word result=(r[0]&65535)|((word)r[1]<<16);
    free(r);
    free(s);
    return result;
}

static word outline32(logical_font32 *f,const word *a,int wide)
{
    word fmt=a[2]&~0x180u;
    const word *matrix=(void *)(uintptr_t)a[6];
    if (!a[3] || !matrix || matrix[0]!=65536 || matrix[1] || matrix[2] || matrix[3]!=65536 ||
        (fmt!=0 && fmt!=1 && (fmt<4 || fmt>6)) || a[1]>65535 ||
        (!wide && !(a[2]&128) && a[1]>255)) return UINT32_MAX;
    uint16_t c=wide || (a[2]&128) ? a[1] : ansi32(a[1]);
    int32_t *r=raster32(f,&c,1,1,1);
    if (!r) return UINT32_MAX;
    int left=r[0],top=r[1],right=0,bottom=0;
    for (int y=0;y<r[1];y++) for (int x=0;x<r[0];x++) {
        if (!((word)r[5+y*r[0]+x]>>24)) continue;
        if (x<left) left=x;
        if (y<top) top=y;
        if (x>=right) right=x+1;
        if (y>=bottom) bottom=y+1;
    }
    if (!right) left=top=0;
    word w=right-left,h=bottom-top;
    word metrics[]={w,h,left,r[2]-top,r[0]&65535};
    memcpy((void *)(uintptr_t)a[3],metrics,sizeof metrics);
    word stride=fmt==1 ? ((w+31)/32)*4 : (w+3)&~3u;
    word bytes=fmt ? h*stride : 0;
    if (bytes && a[5] && a[4]) {
        if (a[4]<bytes) { free(r); return UINT32_MAX; }
        uint8_t *dst=(void *)(uintptr_t)a[5];
        memset(dst,0,bytes);
        for (word y=0;y<h;y++,dst+=stride) for (word x=0;x<w;x++) {
            word alpha=(word)r[5+(y+top)*r[0]+x+left]>>24;
            if (fmt==1) {
                if (alpha>=128) dst[x/8]|=128u>>(x%8);
            } else dst[x]=(alpha*(1u<<(2*(fmt-3)))+127)/255;
        }
    }
    free(r);
    return bytes;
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

// OUTLINETEXTMETRICA uses four byte offsets into the caller's buffer.
// Report a synthetic 1000-unit em for the Android logical face. Vertical
// and ink heights use the selected size, not the font's design units.
static word outline_metrics32(logical_font32 *f,const word *a)
{
    word data[96]={0};
    char *bytes=(char *)data;
    const char *family=(f->pitch&3)==1 || (f->pitch&0xf0)==0x30 ? "monospace" :
                       (f->pitch&0xf0)==0x10 ? "serif" : "sans-serif";
    const char *style=f->weight>=600 ? (f->italic ? "Bold Italic" : "Bold") :
                                      (f->italic ? "Italic" : "Regular");
    const char *names[]={family,family,style,family};
    word len=212;
    for (unsigned i=0;i<4;i++) {
        data[49+i]=len;
        size_t n=strlen(names[i])+1;
        memcpy(bytes+len,names[i],n);
        len+=n;
    }
    if (!a[2]) return len;
    if (!a[1] || !metrics32(f,data+1,0)) return 0;
    data[18]=(f->italic ? 1 : 0)|(f->weight>=600 ? 32 : 0);
    data[20]=1;
    data[23]=1000;
    data[24]=data[30]=data[33]=data[2];
    data[25]=data[32]=data[34]=-data[3];
    data[31]=data[7];
    data[36]=data[45]=data[47]=1;
    data[46]=data[2]/3;
    data[48]=-1;
    for (int i=0;i<2;i++) {
        int32_t *r=raster32(f,i ? "x" : "H",1,0,1);
        if (!r) return 0;
        int first=r[1],end=0;
        for (int y=0;y<r[1];y++) for (int x=0;x<r[0];x++)
            if ((word)r[5+y*r[0]+x]>>24) {
                if (y<first) first=y;
                end=y+1;
                break;
            }
        data[27+i]=end ? end-first : 0;
        free(r);
    }
    if (a[1]<len) {
        len=a[1]<212 ? a[1] : 212;
        memset(data+49,0,16);
    }
    data[0]=len;
    memcpy((void *)(uintptr_t)a[2],data,len);
    return len;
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
    if (ext && (flags&16)) { wide=1; flags&=~16u; }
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
    int32_t mapped[4];
    if (rect && (format || (flags&6))) {
        for (int i=0;i<4;i++) {
            int64_t value=(int64_t)rect[i]+((i&1) ? t->vy : t->vx);
            mapped[i]=value<INT32_MIN ? INT32_MIN : value>INT32_MAX ? INT32_MAX : value;
        }
        rect=mapped;
    }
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
        x+=t->vx; y+=t->vy;
        if (flags&2) paint_run32(b,r,0,0,rect,t,1);
        if (flags&4) clip=rect;
    }
    paint_run32(b,r,x,y,clip,t,0);
    if (b==&screen) dirty=1;
    free(r);
    return result;
}

static word tabbed32(const word *a,text_dc32 *t,logical_font32 *f)
{
    const uint8_t *p=(void *)(uintptr_t)a[3];
    const int32_t *stops=(void *)(uintptr_t)a[6];
    unsigned n=a[4],count=a[5];
    if (!p || n>16384 || count>1024 || (count && !stops) || (t->align&6)) return 0;
    for (unsigned i=0;i<count;i++) if (stops[i]<=0 || (i && stops[i]<=stops[i-1])) return 0;
    bitmap *b=drawing_target(a[0]);
    if (!b) return 0;
    int64_t start=t->align&1 ? t->x : (int32_t)a[1],x=start;
    int64_t y=t->align&1 ? t->y : (int32_t)a[2],origin=(int32_t)a[7];
    unsigned height=0,stop=0;
    for (unsigned i=0;i<=n;) {
        unsigned j=i;
        while (j<n && p[j]!=9) ++j;
        int32_t *r=raster32(f,p+i,j-i,0,1);
        if (!r) return 0;
        height=r[1];
        int offset=(t->align&24)==24 ? r[2] : (t->align&8) ? r[1] : 0;
        paint_run32(b,r,x+t->vx,y+t->vy-offset,NULL,t,0);
        x+=r[0];
        if (j<n) {
            if (count>1) while (stop<count && origin+stops[stop]<=x) ++stop;
            if (count>1 && stop<count) x=origin+stops[stop++];
            else {
                int64_t step=count==1 ? stops[0] : 8LL*r[3];
                if (step<=0) { free(r); return 0; }
                x+=step-((x-origin)%step+step)%step;
            }
        }
        free(r);
        i=j+1;
    }
    if (b==&screen) dirty=1;
    if (t->align&1) t->x=x;
    return (height<<16)|((x-start)&65535);
}

static word gray_string32(const word *a,text_dc32 *t,logical_font32 *f)
{
    // The no-callback path takes an ANSI string directly. Never execute
    // a guest drawing callback while holding graphics_lock.
    if (a[2] || !a[3] || a[4]>16384) return 0;
    const char *s=(void *)(uintptr_t)a[3];
    unsigned n=a[4] ? a[4] : strnlen(s,16384);
    bitmap *b=drawing_target(a[0]);
    if (!b) return 0;
    int32_t *r=raster32(f,s,n,0,1);
    if (!r) return 0;
    text_dc32 faded=*t;
    faded.mode=1;
    faded.fg=0x6d6d6d;
    if (a[7] && a[7]<(word)r[0])
        for (int y=0;y<r[1];y++) memset(r+5+y*r[0]+a[7],0,4*(r[0]-a[7]));
    if (a[8] && a[8]<(word)r[1]) r[1]=a[8];
    paint_run32(b,r,(int64_t)(int32_t)a[5]+t->vx,(int64_t)(int32_t)a[6]+t->vy,NULL,&faded,0);
    free(r);
    if (b==&screen) dirty=1;
    return 1;
}

static word text_request32(const char *name,const word *a,text_dc32 *t)
{
    logical_font32 *f=font32(t->font);
    if (!f) return 0;
    int wide=name[strlen(name)-1]=='W';
    if (!strcmp(name,"TabbedTextOutA")) return tabbed32(a,t,f);
    if (!strcmp(name,"GrayStringA")) return gray_string32(a,t,f);
    if (!strcmp(name,"GetOutlineTextMetricsA")) return outline_metrics32(f,a);
    // Only the kerning request is supported for proportional Latin runs.
    if (!strcmp(name,"GetFontLanguageInfo")) return (f->pitch&3)==1 || (f->pitch&0xf0)==0x30 ? 0 : 8;
    if (!strncmp(name,"GetGlyphOutline",15)) return outline32(f,a,wide);
    if (!strncmp(name,"GetCharacterPlacement",21)) return placement32(f,a,wide);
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
