#include "dialog_control32.h"

// Standard (version zero) DLGTEMPLATE. Decode the packed little-endian
// fields without casting resource bytes to native structs. No class or
// menu overrides, owner drawing, or non-string list items.
typedef struct { const uint8_t *p; uint32_t len,pos; } dialog_reader32;

static int read_dialog32(dialog_reader32 *r,unsigned n)
{
    if (n>r->len-r->pos) return 0;
    r->pos+=n;
    return 1;
}

static unsigned dialog_word32(dialog_reader32 *r)
{
    if (!read_dialog32(r,2)) return UINT32_MAX;
    return r->p[r->pos-2]|(r->p[r->pos-1]<<8);
}

static int dialog_text32(dialog_reader32 *r,uint16_t *dest)
{
    for (unsigned i=0;i<DIALOG_TEXT32;i++) {
        unsigned c=dialog_word32(r);
        if (c>=65535) return 0;
        if (dest) dest[i]=c;
        if (!c) return 1;
    }
    return 0;
}

static int parse_dialog32(dialog32 *d,const uint8_t *data,uint32_t len)
{
    if (!data || len<18) return 0;
    dialog_reader32 r={data,len,0};
    unsigned style=dialog_word32(&r);
    if (dialog_word32(&r)==65535 || !read_dialog32(&r,4)) return 0;
    unsigned count=dialog_word32(&r);
    if (count>DIALOG_CONTROLS32 || !read_dialog32(&r,8) || dialog_word32(&r) ||
        dialog_word32(&r) || !dialog_text32(&r,d->title)) return 0;
    if ((style&64) && (!read_dialog32(&r,2) || !dialog_text32(&r,NULL))) return 0;
    d->selection=-1;
    int lists=0,buttons=0;
    for (unsigned i=0;i<count;i++) {
        if (!read_dialog32(&r,(-r.pos)&3) || r.len-r.pos<18) return 0;
        control32 *c=d->items+i;
        c->style=dialog_word32(&r);
        c->style|=dialog_word32(&r)<<16;
        if (!read_dialog32(&r,12)) return 0;
        c->id=dialog_word32(&r);
        if (dialog_word32(&r)!=65535) return 0;
        c->kind=dialog_word32(&r);
        if (c->kind==128) {
            if (++buttons>3 || (c->style&15)>1 || !c->id || c->id==65535) return 0;
        } else if (c->kind==131) {
            if (++lists>1 || (c->style&0x287a)) return 0;
        } else if (c->kind!=130 || (c->style&31)>2) return 0;
        if (!dialog_text32(&r,c->text) || dialog_word32(&r)!=0) return 0;
    }
    d->count=count;
    return 1;
}

static int dialog_index32(const dialog32 *d,uint32_t h)
{
    unsigned i=h-d->handle-1;
    return i<(unsigned)d->count ? (int)i : -1;
}

static uint32_t dialog_item32(const dialog32 *d,uint32_t id)
{
    for (int i=0;i<d->count;i++) if (d->items[i].id==id) return d->handle+1+i;
    return 0;
}

static uint32_t dialog_tab32(const dialog32 *d,uint32_t from,int backwards)
{
    int index=dialog_index32(d,from);
    if (from && index<0) return 0;
    if (!from && backwards) index=0;
    for (int step=0;step<d->count;step++) {
        index=(index+d->count+(backwards ? -1 : 1))%d->count;
        if ((d->items[index].style&0x18010000)==0x10010000) return d->handle+1+index;
    }
    return 0;
}
