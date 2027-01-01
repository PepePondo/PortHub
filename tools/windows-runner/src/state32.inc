// Saved selections keep their bitmap and font alive, including when a
// different object is currently selected. Indexed exactly like text_states.
typedef struct { text_dc32 text; word bitmap_id,stretch; } state32;
typedef struct { unsigned depth; state32 stack[32]; } history32;
static history32 histories[MAX_DC+32];

static int saved_object32(word id,word except)
{
    for (unsigned i=0;i<MAX_DC+32;i++) {
        if (i<MAX_DC && except==DC_BASE+i) continue;
        const history32 *h=histories+i;
        for (unsigned j=0;j<h->depth;j++) {
            const state32 *s=h->stack+j;
            if (s->bitmap_id==id || s->text.font==id) return 1;
        }
    }
    return 0;
}

static word checkpoint32(const word *a,int save,memory_dc *dc,text_dc32 *t)
{
    history32 *h=histories+(t-text_states);
    word *mode=dc ? &dc->mode : &output[a[0]-0x4100].mode;
    if (save) {
        if (h->depth>=32) return 0;
        h->stack[h->depth++]=(state32){*t,dc ? dc->selected : 0,*mode};
        return h->depth;
    }
    int64_t level=(int32_t)a[1];
    if (level<0) level+=h->depth+1;
    if (level<1 || level>h->depth) return 0;
    const state32 *s=&h->stack[level-1];
    if (dc) {
        bitmap *old=find_image(dc->selected),*next=find_image(s->bitmap_id);
        if (old) old->selected=0;
        if (next) next->selected=1;
        dc->selected=s->bitmap_id;
    }
    *mode=s->stretch;
    *t=s->text;
    h->depth=level-1;
    return 1;
}

static word visibility32(const char *name,const word *a,text_dc32 *t)
{
    bitmap *b=drawing_target(a[0]);
    if (!b) return 0;
    int64_t left=-(int64_t)t->vx,top=-(int64_t)t->vy;
    int64_t right=left+b->width,bottom=top+b->height;
    if (!strcmp(name,"PtVisible")) {
        int32_t x=a[1],y=a[2];
        return x>=left && y>=top && x<right && y<bottom;
    }
    int32_t *rect=(void *)(uintptr_t)a[1];
    if (!rect) return 0;
    if (!strcmp(name,"GetClipBox")) {
        memcpy(rect,(int32_t[]){left,top,right,bottom},16);
        return 2; // SIMPLEREGION
    }
    return rect[0]<rect[2] && rect[1]<rect[3] && rect[0]<right &&
        rect[1]<bottom && rect[2]>left && rect[3]>top;
}

static word viewport32(const char *name,const word *a,text_dc32 *t)
{
    if (strstr(name,"ExtEx")) {
        // MM_TEXT is the only accepted mapping mode. Both extents are
        // fixed to one pixel and extent requests leave them unchanged.
        word prev=a[name[1]=='c' ? 5 : 3];
        if (prev) memcpy((void *)(uintptr_t)prev,(word[]){1,1},8);
        return 1;
    }
    int64_t x=(int32_t)a[1],y=(int32_t)a[2];
    if (name[0]=='O') { x+=t->vx; y+=t->vy; }
    // Keep the inverse origin and the largest supported clip box in LONG range.
    if (x<8192-INT32_MAX || y<8192-INT32_MAX || x>INT32_MAX || y>INT32_MAX) return 0;
    if (a[3]) memcpy((void *)(uintptr_t)a[3],(int32_t[]){t->vx,t->vy},8);
    t->vx=x; t->vy=y;
    return 1;
}
