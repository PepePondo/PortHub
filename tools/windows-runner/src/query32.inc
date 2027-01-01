// Project only PE32 mappings into the 28-byte i386 MEMORY_BASIC_INFORMATION.
// Native mappings and pointers are never returned to a guest.
typedef struct region {
    struct region *next;
    uintptr_t base;
    size_t size;
    int image,internal;
    uint32_t initial;
    unsigned char flags[];
} region;

static uint32_t query32(region *list,uint32_t addr,uint32_t page,void *out,uint32_t bytes)
{
    if (!out || bytes<28 || addr>=0x80000000u) return 0;
    uint32_t start=addr&~(page-1),limit=0x80000000u;
    uint32_t info[7]={start,0,0,0,0x10000,0,0}; // MEM_FREE
    for (region *r=list;r;r=r->next) {
        if (r->base>start) {
            if (r->base<limit) limit=r->base;
            continue;
        }
        if (start-r->base>=r->size) continue;
        size_t i=(start-r->base)/page,end=i+1;
        uint32_t protection=r->flags[i];
        while (end<r->size/page && r->flags[end]==protection) ++end;
        limit=r->base+end*page;
        info[1]=r->base;
        info[2]=r->initial;
        info[4]=protection ? 0x1000 : 0x2000; // MEM_COMMIT or MEM_RESERVE
        info[5]=protection;
        info[6]=r->image ? 0x1000000 : 0x20000;
        break;
    }
    info[3]=limit-start;
    memcpy(out,info,sizeof info);
    return sizeof info;
}

// Check the complete guest interval under the mapping lock. Do not touch
// arbitrary host memory or rely on a fault to detect a bad guest address.
static int bad_range32(region *list,uint32_t addr,uint32_t length,uint32_t page,int write)
{
    if (!length) return 0;
    if (addr>=0x80000000u || length>0x80000000u-addr) return 1;
    while (length) {
        uint32_t info[7];
        if (!query32(list,addr,page,info,sizeof info) || info[4]!=0x1000) return 1;
        if (!(info[5] & (write ? 0xcc : 0xee))) return 1;
        uint32_t run=info[3]-(addr-info[0]);
        if (run>=length) return 0;
        if (!run) return 1;
        length-=run;
        addr+=run;
    }
    return 0;
}

static void system_info32(void *out,uint32_t page,long cpus)
{
    uint32_t count=cpus<1 ? 1 : cpus>32 ? 32 : (uint32_t)cpus;
    // Report the x86 guest architecture and the mapping granularity used
    // by VirtualAlloc, even on devices with 16 KiB physical pages.
    uint32_t info[9]={0,page,0x10000,0x7ffeffff,UINT32_MAX>>(32-count),
                      count,586,65536,6};
    memcpy(out,info,sizeof info);
}
