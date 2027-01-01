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
