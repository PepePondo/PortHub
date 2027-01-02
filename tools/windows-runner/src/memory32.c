// i386 page permissions describe guest instructions. Never map game bytes
// as executable ARM code. Only change mappings owned by this guest.
#include "bx.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
extern void set_last_error(uint32_t);
extern void guest32_invalidate(uintptr_t, size_t, int);
#include "query32.inc"
static region *regions;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static int permissions(unsigned flags)
{
    switch (flags) {
        case 1: return PROT_NONE;
        case 2: return PROT_READ;
        case 4: case 8: return PROT_READ|PROT_WRITE;
        case 16: case 32: return PROT_READ|PROT_EXEC;
        case 64: case 128: return PROT_READ|PROT_WRITE|PROT_EXEC;
        default: return -1;
    }
}

static region *track(uintptr_t base, size_t n, int image)
{
    region *r = calloc(1,sizeof *r+n/getpagesize());
    if (!r) return NULL;
    r->base=base; r->size=n; r->image=image;
    r->next=regions; regions=r;
    return r;
}

// Stacks, heaps and bridge storage are visible to VirtualQuery only.
// They cannot be freed or reprotected through the VirtualAlloc API.
int guest32_track_internal(void *base,size_t bytes)
{
    size_t page=getpagesize(),n=(bytes+page-1)&~(page-1);
    pthread_mutex_lock(&lock);
    region *r=track((uintptr_t)base,n,0);
    if (r) {
        r->internal=1;
        r->initial=4;
        memset(r->flags,4,n/page);
    }
    pthread_mutex_unlock(&lock);
    return r!=NULL;
}

void guest32_update_internal(void *base,int protection)
{
    pthread_mutex_lock(&lock);
    region **link=&regions;
    while (*link && (*link)->base!=(uintptr_t)base) link=&(*link)->next;
    region *r=*link;
    if (r && r->internal) {
        if (protection) memset(r->flags,protection,r->size/getpagesize());
        else { *link=r->next; free(r); }
    }
    pthread_mutex_unlock(&lock);
}

int guest32_track_image(void *base, size_t n)
{
    size_t page=getpagesize();
    n=(n+page-1)&~(page-1);
    pthread_mutex_lock(&lock);
    region *r=regions;
    while (r && r->base!=(uintptr_t)base) r=r->next;
    if (!r || !r->internal || r->size!=n) r=NULL;
    if (r) {
        r->internal=0;
        r->image=1;
        r->initial=64;
        memset(r->flags,64,n/page);
        bx_register_code(base,n,PROT_READ|PROT_WRITE|PROT_EXEC);
    }
    pthread_mutex_unlock(&lock);
    return r!=NULL;
}

static uint32_t fail(unsigned code) { set_last_error(code); return 0; }

static uint32_t request(const char *name, const uint32_t *a)
{
    uintptr_t p=a[0], page=getpagesize(), start=p&~(page-1);
    if (!strcmp(name,"GetSystemInfo")) {
        if (p) system_info32((void *)p,page,sysconf(_SC_NPROCESSORS_ONLN));
        return 0;
    }
    if (!strcmp(name,"ReadProcessMemory")) {
        // Only the guest's own pseudo-handle and tracked guest mappings.
        // The region lock covers validation and the entire copy.
        if (a[0]!=UINT32_MAX) return fail(6);
        uint32_t *count=(void *)(uintptr_t)a[4];
        if (count && bad_range32(regions,a[4],4,page,1)) return fail(998);
        if (bad_range32(regions,a[1],a[3],page,0) ||
            bad_range32(regions,a[2],a[3],page,1)) {
            if (count) memset(count,0,4);
            return fail(299);
        }
        if (a[3]) memmove((void *)(uintptr_t)a[2],(void *)(uintptr_t)a[1],a[3]);
        if (count) memcpy(count,&a[3],4);
        return 1;
    }
    if (!strncmp(name,"IsBad",5))
        return bad_range32(regions,a[0],name[5]=='C' ? 1 : a[1],page,name[5]=='W');
    if (!strcmp(name,"VirtualQuery")) {
        uint32_t n=query32(regions,a[0],page,(void *)(uintptr_t)a[1],a[2]);
        return n ? n : fail(87);
    }
    size_t size=a[1];
    if (!strcmp(name,"FlushInstructionCache")) {
        if (a[0]!=UINT32_MAX) return fail(6);
        if (!a[1]) {
            for (region *r=regions;r;r=r->next) guest32_invalidate(r->base,r->size,0);
        } else {
            if (a[1]>=0x80000000u || a[2]>0x80000000u-a[1]) return fail(87);
            if (a[2]) guest32_invalidate(a[1],a[2],0);
        }
        return 1;
    }
    int alloc=!strcmp(name,"VirtualAlloc"), release=!strcmp(name,"VirtualFree");
    if (p>=0x80000000u || size>0x80000000u-p || (!size && !release)) return fail(87);
    size_t n=((p-start)+size+page-1)&~(page-1);
    unsigned flags=alloc ? a[3] : a[2];
    int prot=permissions(flags);
    if (!release && prot<0) return fail(87);
    if (alloc && (!(a[2]&0x3000) || (a[2]&~0x103000u))) return fail(87);
    if (alloc && (!p || (a[2]&0x2000))) {
        if (n>(512u<<20) || (p && (p&65535))) return fail(487);
        int committed=a[2]&0x1000;
        uintptr_t hint=p ? p : 0x10000000;
        static uintptr_t next=0x10000000;
        if (!p && next<=0x80000000u-n) hint=next;
        for (unsigned pass=0;pass<2;pass++,hint=0x10000000)
        for (;hint<=0x80000000u-n;hint+=0x10000) {
            void *m=mmap((void *)hint,n,committed ? prot&~PROT_EXEC : PROT_NONE,
                         MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
            if (m==MAP_FAILED) return fail(8);
            if ((uintptr_t)m==hint) {
                region *r=track(hint,n,0);
                if (!r) { munmap(m,n); return fail(8); }
                r->initial=flags;
                if (committed) {
                    memset(r->flags,flags,n/page);
                    if (prot&PROT_EXEC) bx_register_code(m,n,prot);
                }
                if (!p) next=(hint+n+65535)&~(uintptr_t)65535;
                return hint;
            }
            munmap(m,n);
            if (p) return fail(487);
        }
        return fail(8);
    }
    region **link=&regions;
    while (*link && !(start>=(*link)->base && start<(*link)->base+(*link)->size))
        link=&(*link)->next;
    region *r=*link;
    if (!r || r->internal || n>r->size-(start-r->base)) return fail(487);
    unsigned char *old=r->flags+(start-r->base)/page;
    if (release) {
        if (r->image) return fail(487);
        if (a[2]==0x8000 && p==r->base && !size) {
            guest32_invalidate(start,r->size,1);
            munmap((void *)start,r->size);
            *link=r->next; free(r);
            return 1;
        }
        if (a[2]!=0x4000 || (!size && p!=r->base)) return fail(87);
        if (!size) n=r->size;
        flags=prot=0;
    } else if (!alloc) {
        if (!a[3]) return fail(87);
        for (size_t i=0;i<n/page;i++) if (!old[i]) return fail(487);
    }
    if (mprotect((void *)start,n,prot&~PROT_EXEC)) return fail(487);
    if (!alloc && !release) memcpy((void *)(uintptr_t)a[3],&(uint32_t){*old},4);
    if (release) madvise((void *)start,n,MADV_DONTNEED);
    guest32_invalidate(start,n,0);
    bx_register_code((void *)start,n,prot);
    memset(old,flags,n/page);
    return alloc ? start : 1;
}

uint32_t guest32_memory(const char *name, const uint32_t *a)
{
    pthread_mutex_lock(&lock);
    uint32_t result=request(name,a);
    pthread_mutex_unlock(&lock);
    return result;
}
