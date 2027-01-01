// Standard horizontal and vertical scrollbars of the single guest window.
// Keep arithmetic wider than LONG for ranges that cross zero.
typedef struct { int32_t lo,hi,pos; u32 page; } scroll32;
static scroll32 bars32[2];

static u32 scroll_request32(const char *name,const u32 *a,u32 *style)
{
    if (!strcmp(name,"ShowScrollBar")) {
        u32 mask=a[1]==0 ? 0x100000 : a[1]==1 ? 0x200000 : a[1]==3 ? 0x300000 : 0;
        if (!mask) return 0;
        if (a[2]) *style|=mask;
        else *style&=~mask;
        return 1;
    }
    if (a[1]>1) return 0;
    scroll32 *b=bars32+a[1],next=*b;
    if (!strcmp(name,"GetScrollPos")) return b->pos;
    if (!strcmp(name,"GetScrollRange")) {
        if (!a[2] || !a[3]) return 0;
        *(int32_t *)(uintptr_t)a[2]=b->lo;
        *(int32_t *)(uintptr_t)a[3]=b->hi;
        return 1;
    }
    if (!strcmp(name,"SetScrollRange")) {
        next.lo=a[2]; next.hi=a[3];
    } else if (!strcmp(name,"SetScrollPos")) next.pos=a[2];
    else {
        u32 *s=(void *)(uintptr_t)a[2];
        if (!s || (s[0]!=28 && s[0]!=24) || (s[1]&~31u)) return 0;
        u32 mask=s[1];
        if (!strcmp(name,"GetScrollInfo")) {
            if (mask&1) { s[2]=b->lo; s[3]=b->hi; }
            if (mask&2) s[4]=b->page;
            if (mask&4) s[5]=b->pos;
            if ((mask&16) && s[0]==28) s[6]=b->pos;
            return !!(mask&23);
        }
        if (mask&1) { next.lo=s[2]; next.hi=s[3]; }
        if (mask&2) next.page=s[4];
        if (mask&4) next.pos=s[5];
    }
    int64_t span=(int64_t)next.hi-next.lo+1;
    if (span<=0 || span>2147483648LL) return 0;
    if (next.page>span) next.page=span;
    int64_t last=(int64_t)next.hi-(next.page ? next.page-1 : 0);
    if (next.pos>last) next.pos=last;
    if (next.pos<next.lo) next.pos=next.lo;
    u32 prior=b->pos;
    *b=next;
    if (!strcmp(name,"SetScrollRange")) return 1;
    return !strcmp(name,"SetScrollPos") ? prior : b->pos;
}

// Window properties have window lifetime. Registered message names are
// process-wide and survive a window being destroyed and recreated.
typedef struct { u16 key[256]; u32 atom,value; } property32;
static property32 properties32[64];
static u16 messages32[128][256];

static int equal_key32(const u16 *x,const u16 *y)
{
    while (*x && *y) {
        u16 c=*x++,d=*y++;
        if (c>='A' && c<='Z') c+=32;
        if (d>='A' && d<='Z') d+=32;
        if (c!=d) return 0;
    }
    return *x==*y;
}

static int read_key32(u16 *out,unsigned cap,u32 address,int wide)
{
    if (address<65536) return 0;
    if (!wide) {
        const char *s=(void *)(uintptr_t)address;
        if (strnlen(s,cap)==cap) return 0;
        u2w(s,out,cap-1);
        out[cap-1]=0;
        return 1;
    }
    const u16 *p=(void *)(uintptr_t)address;
    for (unsigned i=0;i<cap;i++) if (!(out[i]=p[i])) return 1;
    return 0;
}

static int match_key32(u32 address,const u16 *expected,int wide)
{
    u16 text[1024]={0};
    return read_key32(text,1024,address,wide) && equal_key32(text,expected);
}

static u32 property_request32(const char *name,const u32 *a)
{
    int wide=name[strlen(name)-1]=='W';
    if (!strncmp(name,"RegisterWindowMessage",21)) {
        u16 key[256]={0};
        if (!read_key32(key,256,a[0],wide) || !key[0]) return 0;
        for (unsigned i=0;i<128;i++) {
            if (!messages32[i][0]) memcpy(messages32[i],key,sizeof key);
            if (equal_key32(messages32[i],key)) return 0xc000+i;
        }
        return 0;
    }
    property32 incoming={0},*slot=NULL;
    if (!a[1]) return 0;
    if (a[1]<65536) incoming.atom=a[1];
    else if (!read_key32(incoming.key,256,a[1],wide) || !incoming.key[0]) return 0;
    for (unsigned i=0;i<64;i++) {
        property32 *p=properties32+i;
        if (!p->atom && !p->key[0]) { if (!slot) slot=p; continue; }
        if (p->atom!=incoming.atom || !equal_key32(p->key,incoming.key)) continue;
        if (name[0]=='S') { p->value=a[2]; return 1; }
        u32 value=p->value;
        if (name[0]=='R') *p=(property32){0};
        return value;
    }
    if (name[0]!='S' || !slot) return 0;
    incoming.value=a[2];
    *slot=incoming;
    return 1;
}

// Only one guest window is supported. The final request supplies the
// flags, including SWP_NOMOVE and SWP_NOSIZE, at commit time.
typedef struct { u32 token,args[7]; } batch32;
static _Thread_local batch32 batches32[8];
static _Thread_local u32 generation32;
