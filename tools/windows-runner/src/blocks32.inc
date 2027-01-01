// Local and Global allocations share the process heap. A movable handle
// remains valid while unlocked storage is resized, discarded or replaced.
// All metadata and payload transitions are covered by heap_lock.
typedef struct block32 {
    struct block32 *next;
    uint32_t handle,address,flags,locks;
} block32;
static block32 *blocks;
static uint32_t serial;

static uint32_t block_request(const char *op,const uint32_t *a)
{
    const char *action=op+(*op=='L' ? 5 : 6);
    uint32_t heap=process_heap.handle;
    if (!strcmp(action,"Alloc")) {
        uint32_t flags=a[0],size=a[1];
        block32 *b=calloc(1,sizeof *b);
        if (!b) { set_last_error(8); return 0; }
        b->flags=flags&0x102;
        if (size || !(flags&2)) {
            b->address=heap_request("HeapAlloc",(uint32_t[]){heap,flags&64 ? 8 : 0,size});
            if (!b->address) { free(b); set_last_error(8); return 0; }
        }
        b->handle=flags&2 ? 0x90000002u|((++serial&0x1ffffff)<<3) : b->address;
        b->next=blocks;
        blocks=b;
        return b->handle;
    }
    block32 **link=&blocks;
    int lookup=!strcmp(action,"Handle");
    while (*link && (*link)->handle!=a[0] && !(lookup && a[0] && (*link)->address==a[0]))
        link=&(*link)->next;
    block32 *b=*link;
    if (!b) {
        if (a[0]) set_last_error(6);
        if (!strcmp(action,"Free")) return a[0];
        return !strcmp(action,"Flags") ? 0x8000 : 0;
    }
    int movable=b->flags&2;
    if (lookup) return b->handle;
    if (!strcmp(action,"Flags"))
        return (b->flags&256)|b->locks|(b->address ? 0 : 0x4000);
    if (!strcmp(action,"Size"))
        return b->address ? heap_request("HeapSize",(uint32_t[]){heap,0,b->address}) : 0;
    if (!strcmp(action,"Lock")) {
        if (!b->address) { set_last_error(157); return 0; }
        if (movable && b->locks<255) b->locks++;
        return b->address;
    }
    if (!strcmp(action,"Unlock")) {
        if (!movable) return *op=='G';
        if (!b->locks) { set_last_error(158); return 0; }
        if (--b->locks) return 1;
        set_last_error(0);
        return 0;
    }
    if (!strcmp(action,"Free")) {
        if (b->address && !heap_request("HeapFree",(uint32_t[]){heap,0,b->address})) return a[0];
        *link=b->next;
        free(b);
        return 0;
    }
    if (strcmp(action,"ReAlloc")) return 0;
    uint32_t flags=a[2],size=a[1];
    if (flags&128) { // GMEM_MODIFY
        if (!movable && (flags&2)) {
            b->flags|=2;
            b->handle=0x90000002u|((++serial&0x1ffffff)<<3);
        }
        b->flags=(b->flags&2)|(flags&256);
        return b->handle;
    }
    if (!size && movable) {
        if (b->locks) { set_last_error(212); return 0; }
        if (b->address) heap_request("HeapFree",(uint32_t[]){heap,0,b->address});
        b->address=0;
        return b->handle;
    }
    uint32_t options=flags&64 ? 8 : 0;
    if (b->locks || (!movable && !(flags&2))) options|=16;
    uint32_t address=b->address ?
        heap_request("HeapReAlloc",(uint32_t[]){heap,options,b->address,size}) :
        heap_request("HeapAlloc",(uint32_t[]){heap,options,size});
    if (!address) { set_last_error(8); return 0; }
    b->address=address;
    if (!movable) b->handle=address;
    return b->handle;
}
