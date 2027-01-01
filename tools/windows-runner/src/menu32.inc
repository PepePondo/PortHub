// Owned by the PE32 UI thread. Each popup has a single parent. Never
// retain guest string pointers after AppendMenu or ModifyMenu returns.
enum { MENU_BASE32=0xa100, MENU_LIMIT32=32, ITEM_LIMIT32=64 };
typedef struct {
    u32 id,flags,unchecked,checked;
    uint16_t label[128];
} item32;
typedef struct {
    u32 live,parent,count;
    item32 items[ITEM_LIMIT32];
} menu32;
static menu32 menus32[MENU_LIMIT32];

static menu32 *lookup_menu32(u32 h)
{
    u32 i=h-MENU_BASE32;
    return i<MENU_LIMIT32 && menus32[i].live ? menus32+i : NULL;
}

static void destroy_menu32(menu32 *m)
{
    m->live=0;
    for (unsigned i=0;i<m->count;i++) if (m->items[i].flags&16) {
        menu32 *child=lookup_menu32(m->items[i].id);
        if (child) destroy_menu32(child);
    }
}

static item32 *find_item32(menu32 *m,u32 key,u32 flags)
{
    if (flags&0x400) return key<m->count ? m->items+key : NULL;
    for (unsigned i=0;i<m->count;i++) {
        item32 *it=m->items+i;
        if (it->flags&16) {
            menu32 *child=lookup_menu32(it->id);
            item32 *sub=child ? find_item32(child,key,flags) : NULL;
            if (sub) return sub;
        } else if (it->id==key) return it;
    }
    return NULL;
}

extern const uint8_t *guest32_resource(u32,u32,u32,u32 *);
static u32 menu_request32(const char *,const u32 *);

static unsigned read16_menu32(const uint8_t *p)
{
    return p[0]|(p[1]<<8);
}

// Standard MENU templates. An end flag closes one level. Limit recursion
// and unwind partial trees on malformed data or exhausted menu handles.
static u32 parse_menu32(const uint8_t **pos,const uint8_t *end,unsigned depth)
{
    if (depth>=MENU_LIMIT32) return 0;
    u32 handle=menu_request32("CreateMenu",NULL);
    menu32 *m=lookup_menu32(handle);
    if (!m) return 0;
    while (m->count<ITEM_LIMIT32 && end-*pos>=2) {
        unsigned flags=read16_menu32(*pos);
        *pos+=2;
        if (flags&0x104) break;
        item32 *it=m->items+m->count;
        it->flags=flags&~0x80;
        if (!(flags&16)) {
            if (end-*pos<2) break;
            it->id=read16_menu32(*pos);
            *pos+=2;
        }
        for (unsigned j=0;;j++) {
            if (j==128 || end-*pos<2) goto failed;
            it->label[j]=read16_menu32(*pos);
            *pos+=2;
            if (!it->label[j]) break;
        }
        if (flags&16) {
            it->id=parse_menu32(pos,end,depth+1);
            if (!it->id) break;
            lookup_menu32(it->id)->parent=handle;
        }
        m->count++;
        if (flags&0x80) return handle;
    }
failed:
    destroy_menu32(m);
    return 0;
}

static u32 load_menu32(u32 module,u32 id)
{
    u32 len;
    const uint8_t *p=guest32_resource(module,4,id,&len);
    if (!p || len<4 || read16_menu32(p) || read16_menu32(p+2)>len-4) return 0;
    const uint8_t *end=p+len;
    p+=4+read16_menu32(p+2);
    return parse_menu32(&p,end,0);
}

typedef struct { u32 module,id; const uint8_t *data; unsigned count; } accel32;
static accel32 shortcuts32[32];
enum { ACCEL_BASE32=0xd100 };
static u32 load_accel32(u32 module,u32 id)
{
    u32 len;
    const uint8_t *p=guest32_resource(module,9,id,&len);
    if (!p || len<8 || len%8 || len>8192 || !(p[len-8]&128)) return 0;
    for (unsigned i=0;i<32;i++) {
        accel32 *a=shortcuts32+i;
        if (!a->data) *a=(accel32){module,id,p,len/8};
        if (a->module==module && a->id==id) return ACCEL_BASE32+i;
    }
    return 0;
}

static u32 shortcut32(u32 table,const u32 *msg,unsigned modifiers)
{
    unsigned i=table-ACCEL_BASE32;
    if (i>=32 || !msg) return 0;
    const accel32 *a=shortcuts32+i;
    for (unsigned j=0;j<a->count;j++) {
        const uint8_t *p=a->data+8*j;
        unsigned flags=p[0],kind=msg[1];
        if (flags&1) {
            if ((kind!=0x100 && kind!=0x104) || (flags&28)!=modifiers) continue;
        } else if ((kind!=0x102 && kind!=0x106) || (flags&16)!=(modifiers&16)) continue;
        if (msg[2]==read16_menu32(p+2)) return 0x10000|read16_menu32(p+4);
    }
    return 0;
}

// Logical USER handles. Keep the chosen resource mapped for the lifetime
// of its module. Cursor selection is guest state, not an Android overlay.
typedef struct {
    u32 module,group,kind,size;
    const uint8_t *data;
} picture32;
static picture32 pictures32[128];

static u32 picture_handle32(u32 module,u32 id,u32 kind)
{
    if (!id || id>65535) return 0;
    for (unsigned i=0;i<128;i++) {
        picture32 *p=pictures32+i;
        if (p->kind) {
            if (p->module==module && p->group==id && p->kind==kind) return 0xd200+i;
            continue;
        }
        picture32 next={.module=module,.group=id,.kind=kind};
        if (!module) {
            // Shared IDI_* and IDC_* identities have no guest bitmap.
            int known=kind==1 ? (id>=32512 && id<=32516) || (id>=32640 && id<=32646) ||
                (id>=32648 && id<=32651) : id>=32512 && id<=32518;
            if (!known) return 0;
        } else {
            u32 len;
            const uint8_t *group=guest32_resource(module,kind==1 ? 12 : 14,id,&len);
            if (!group || len<6 || read16_menu32(group) ||
                read16_menu32(group+2)!=(kind==1 ? 2 : 1)) return 0;
            unsigned count=read16_menu32(group+4);
            if (!count || count>(len-6)/14) return 0;
            unsigned best=UINT32_MAX;
            for (unsigned j=0;j<count;j++) {
                const uint8_t *entry=group+6+j*14;
                unsigned width=kind==1 ? read16_menu32(entry) : entry[0] ? entry[0] : 256;
                unsigned delta=width>32 ? width-32 : 32-width;
                if (!width || delta>=best) continue;
                u32 bytes=0,declared=read16_menu32(entry+8)|((u32)read16_menu32(entry+10)<<16);
                const uint8_t *data=guest32_resource(module,kind,read16_menu32(entry+12),&bytes);
                if (!data || bytes<declared || declared<(kind==1 ? 16u : 12u)) continue;
                next.data=data;
                next.size=declared;
                best=delta;
            }
            if (!next.data) return 0;
        }
        *p=next;
        return 0xd200+i;
    }
    return 0;
}

static u32 menu_request32(const char *name,const u32 *a)
{
    if (!strncmp(name,"LoadIcon",8) || !strncmp(name,"LoadCursor",10))
        return picture_handle32(a[0],a[1],name[4]=='C' ? 1 : 3);
    if (!strcmp(name,"GetMenuCheckMarkDimensions")) return 13|(13u<<16);
    if (!strncmp(name,"LoadMenu",8)) return load_menu32(a[0],a[1]);
    if (!strcmp(name,"CreateMenu") || !strcmp(name,"CreatePopupMenu")) {
        for (unsigned i=0;i<MENU_LIMIT32;i++) if (!menus32[i].live) {
            memset(menus32+i,0,sizeof(menu32));
            menus32[i].live=1;
            return MENU_BASE32+i;
        }
        return 0;
    }
    menu32 *m=lookup_menu32(a[0]);
    if (!strcmp(name,"IsMenu")) return m!=NULL;
    if (!strcmp(name,"DestroyMenu")) {
        if (!m || m->parent) return 0;
        destroy_menu32(m);
        return 1;
    }
    if (!strcmp(name,"GetMenuItemCount")) return m ? m->count : UINT32_MAX;
    if (!strcmp(name,"GetMenuItemID") || !strcmp(name,"GetSubMenu")) {
        item32 *it=m && a[1]<m->count ? m->items+a[1] : NULL;
        if (name[3]=='S') return it && (it->flags&16) ? it->id : 0;
        return it && !(it->flags&16) ? it->id : UINT32_MAX;
    }
    int append=!strncmp(name,"AppendMenu",10);
    if (append || !strncmp(name,"ModifyMenu",10)) {
        if (!m || (append && m->count==ITEM_LIMIT32)) return 0;
        const u32 *v=a+(append ? 1 : 2);
        item32 *it=append ? m->items+m->count : find_item32(m,a[1],v[0]);
        // Bitmap, owner draw and replacing popup links are unsupported.
        if (!it || (v[0]&0x104) || (!append && ((it->flags|v[0])&16))) return 0;
        item32 next={.flags=v[0]&~0x400u,.id=v[1]};
        if (v[2] && !(v[0]&0x800)) {
            for (unsigned i=0;i<128;i++) {
                uint16_t c=name[10]=='W' ? ((const uint16_t *)(uintptr_t)v[2])[i]
                                         : ((const uint8_t *)(uintptr_t)v[2])[i];
                if (!c) break;
                if (i==127) return 0;
                next.label[i]=c;
            }
        }
        if (v[0]&16) {
            menu32 *sub=lookup_menu32(v[1]);
            if (!sub || sub->parent) return 0;
            for (menu32 *p=m;p;p=lookup_menu32(p->parent)) if (p==sub) return 0;
            sub->parent=a[0];
        }
        *it=next;
        if (append) m->count++;
        return 1;
    }
    if (!strcmp(name,"SetMenuItemBitmaps")) {
        item32 *it=m ? find_item32(m,a[1],a[2]) : NULL;
        if (!it) return 0;
        it->unchecked=a[3];
        it->checked=a[4];
        return 1;
    }
    if (!strncmp(name,"GetMenuItemInfo",15)) {
        item32 *it=m ? find_item32(m,a[1],a[2] ? 0x400 : 0) : NULL;
        u32 *out=(void *)(uintptr_t)a[3];
        if (!it || !out || (out[0]!=44 && out[0]!=48) || (out[1]&~15u)) return 0;
        if (out[1]&1) out[3]=it->flags&0x100b;
        if (out[1]&2) out[4]=it->id;
        if (out[1]&4) out[5]=(it->flags&16) ? it->id : 0;
        if (out[1]&8) { out[6]=it->checked; out[7]=it->unchecked; }
        return 1;
    }
    if (!strncmp(name,"GetMenuString",13)) {
        item32 *it=m ? find_item32(m,a[1],a[4]) : NULL;
        if (!it) return 0;
        unsigned n=0;
        while (it->label[n]) n++;
        if (!a[2] || !a[3]) return n;
        if (n>=a[3]) n=a[3]-1;
        for (unsigned i=0;i<=n;i++) {
            uint16_t c=i<n ? it->label[i] : 0;
            if (name[13]=='W') ((uint16_t *)(uintptr_t)a[2])[i]=c;
            else ((uint8_t *)(uintptr_t)a[2])[i]=c>255 ? '?' : c;
        }
        return n;
    }
    item32 *it=m ? find_item32(m,a[1],a[2]) : NULL;
    if (!it) return UINT32_MAX;
    if (!strcmp(name,"GetMenuState")) {
        menu32 *child=(it->flags&16) ? lookup_menu32(it->id) : NULL;
        return child ? (it->flags&255)|(child->count<<8) : it->flags;
    }
    u32 mask=!strcmp(name,"CheckMenuItem") ? 8 : 3;
    u32 old=it->flags&mask;
    it->flags=(it->flags&~mask)|(a[2]&mask);
    return old;
}
