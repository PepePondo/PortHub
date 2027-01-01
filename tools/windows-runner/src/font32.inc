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

static word text_request32(const char *name,const word *a,text_dc32 *t)
{
    logical_font32 *f=font32(t->font);
    if (!f) return 0;
    int wide=name[strlen(name)-1]=='W';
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
