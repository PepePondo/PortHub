// Private metadata stays outside guest mappings. Only aligned, low payload
// addresses and opaque heap handles cross the PE32 boundary.
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern void *guest32_low(uint32_t,size_t);
extern void guest32_unmap(void *,size_t);
extern void set_last_error(uint32_t);

typedef struct span span;
struct span {
    uint8_t *data;
    uint32_t capacity,requested,busy;
    span *prev,*next;             // Adjacent spans in one mapping.
    span *link,*back;             // Free list or live allocation bucket.
};
typedef struct arena {
    struct arena *next;
    span *first;
    uint32_t bytes;
} arena;
typedef struct heap32 {
    uint32_t handle,limit;
    struct heap32 *next;
    arena *arenas;
    span *available,*live[256];
} heap32;

static heap32 process_heap={.handle=0x70000001};
static uint32_t serial=0x70000001;
static pthread_mutex_t heap_lock=PTHREAD_MUTEX_INITIALIZER;

static void insert_span(span **head,span *s)
{
    s->link=*head;
    if (*head) (*head)->back=s;
    s->back=NULL;
    *head=s;
}

static void remove_span(span **head,span *s)
{
    if (s->link) s->link->back=s->back;
    if (s->back) s->back->link=s->link;
    else *head=s->link;
}

static span **bucket(heap32 *h,uintptr_t p)
{
    return &h->live[((p>>3)^(p>>13)^(p>>20))&255];
}

static span *find_span(heap32 *h,uint32_t address)
{
    for (span *s=*bucket(h,address);s;s=s->link)
        if ((uintptr_t)s->data==address) return s;
    return NULL;
}

static int extend_heap(heap32 *h,uint32_t bytes)
{
    if (bytes>0x7fff0000u) return 0;
    arena *a=calloc(1,sizeof *a);
    span *s=calloc(1,sizeof *s);
    if (!a || !s || !(s->data=guest32_low(0x48000000,bytes))) {
        free(s); free(a);
        return 0;
    }
    s->capacity=a->bytes=bytes;
    a->first=s;
    a->next=h->arenas;
    h->arenas=a;
    insert_span(&h->available,s);
    return 1;
}

static void drop_arena(arena *a)
{
    guest32_unmap(a->first->data,a->bytes);
    for (span *s=a->first,*next;s;s=next) {
        next=s->next;
        free(s);
    }
    free(a);
}

static void absorb_next(heap32 *h,span *s)
{
    span *other=s->next;
    remove_span(&h->available,other);
    s->capacity+=other->capacity;
    s->next=other->next;
    if (s->next) s->next->prev=s;
    free(other);
}

static void split_tail(heap32 *h,span *s,uint32_t bytes)
{
    if (s->capacity<=bytes) return;
    span *tail=calloc(1,sizeof *tail);
    if (!tail) return; // Retain the entire span if metadata is scarce.
    tail->data=s->data+bytes;
    tail->capacity=s->capacity-bytes;
    s->capacity=bytes;
    tail->prev=s;
    tail->next=s->next;
    s->next=tail;
    if (tail->next) {
        tail->next->prev=tail;
        if (!tail->next->busy) absorb_next(h,tail);
    }
    insert_span(&h->available,tail);
}

static void release_span(heap32 *h,span *s)
{
    remove_span(bucket(h,(uintptr_t)s->data),s);
    s->busy=s->requested=0;
    if (s->next && !s->next->busy) absorb_next(h,s);
    span *prev=s->prev;
    insert_span(&h->available,s);
    if (prev && !prev->busy) { absorb_next(h,prev); s=prev; }
    // Keep small arenas warm. Large one-off allocations should return
    // address space to the guest immediately.
    if (!s->prev && !s->next && !h->limit && s->capacity>65536) {
        arena **p=&h->arenas;
        while ((*p)->first!=s) p=&(*p)->next;
        arena *a=*p;
        *p=a->next;
        remove_span(&h->available,s);
        drop_arena(a);
    }
}

static uint32_t allocate_span(heap32 *h,span *old,uint32_t flags,uint32_t size)
{
    if (size>0x7fff0000u) return 0;
    uint32_t bytes=size ? (size+7)&~7u : 8;
    span *s=old;
    if (s && s->capacity<bytes && s->next && !s->next->busy &&
        s->capacity+s->next->capacity>=bytes) absorb_next(h,s);
    if (!s || s->capacity<bytes) {
        if (old && (flags&16)) return 0;
        for (s=h->available;s && s->capacity<bytes;s=s->link) {}
        if (!s) {
            if (h->limit || !extend_heap(h,bytes<65536 ? 65536 : bytes)) return 0;
            s=h->available;
        }
        remove_span(&h->available,s);
        insert_span(bucket(h,(uintptr_t)s->data),s);
    }
    split_tail(h,s,bytes);
    uint32_t prior=old ? old->requested : 0;
    if (old && old!=s) {
        memcpy(s->data,old->data,prior);
        // Mark the destination live before coalescing its neighbors.
        s->busy=1;
        s->requested=size;
        release_span(h,old);
    }
    if ((flags&8) && size>prior) memset(s->data+prior,0,size-prior);
    s->busy=1;
    s->requested=size;
    return (uintptr_t)s->data;
}

static int validate_heap(heap32 *h)
{
    for (arena *a=h->arenas;a;a=a->next) {
        uint32_t offset=0;
        span *prev=NULL;
        for (span *s=a->first;s;s=s->next) {
            if (s->prev!=prev || s->data!=a->first->data+offset ||
                !s->capacity || s->capacity>a->bytes-offset || s->requested>s->capacity)
                return 0;
            if (s->busy && find_span(h,(uintptr_t)s->data)!=s) return 0;
            if (prev && !s->busy && !prev->busy) return 0;
            offset+=s->capacity;
            prev=s;
        }
        if (offset!=a->bytes) return 0;
    }
    return 1;
}

// PE32 PROCESS_HEAP_ENTRY. The cursor belongs to the caller. Do not store
// pointers into our metadata in its reserved words.
typedef struct {
    uint32_t address,bytes;
    uint8_t overhead,region;
    uint16_t flags;
    uint32_t reserved[4];
} entry32_heap;

static int walk_heap(heap32 *h,entry32_heap *entry)
{
    if (!entry) { set_last_error(87); return 0; }
    uint32_t after=entry->address,index=0;
    for (arena *a=h->arenas;a;a=a->next,index++) {
        for (span *s=a->first;s;s=s->next) {
            if (after) {
                if (after==(uintptr_t)s->data) after=0;
                continue;
            }
            *entry=(entry32_heap){.address=(uintptr_t)s->data,
                .bytes=s->busy ? s->requested : s->capacity,
                .region=(uint8_t)index,.flags=s->busy ? 4 : 0};
            return 1;
        }
    }
    set_last_error(after ? 87 : 259); // ERROR_NO_MORE_ITEMS at end
    return 0;
}

static uint32_t heap_request(const char *name,const uint32_t *a)
{
    if (!strcmp(name,"GetProcessHeap")) return process_heap.handle;
    if (!strcmp(name,"HeapCreate")) {
        if ((a[0]&~1u) || (a[2] && a[1]>a[2]) || serial==UINT32_MAX) return 0;
        heap32 *h=calloc(1,sizeof *h);
        if (!h) return 0;
        h->limit=a[2];
        uint32_t initial=h->limit ? h->limit : a[1];
        if (initial && !extend_heap(h,initial)) { free(h); return 0; }
        h->handle=++serial;
        h->next=process_heap.next;
        process_heap.next=h;
        return h->handle;
    }
    heap32 *h=&process_heap,*prev=NULL;
    while (h && h->handle!=a[0]) { prev=h; h=h->next; }
    int query=!strcmp(name,"HeapSize");
    if (!h) { set_last_error(6); return query ? UINT32_MAX : 0; }
    if (!strcmp(name,"HeapDestroy")) {
        if (!prev) return 0;
        prev->next=h->next;
        while (h->arenas) {
            arena *a=h->arenas;
            h->arenas=a->next;
            drop_arena(a);
        }
        free(h);
        return 1;
    }
    if (!strcmp(name,"HeapWalk")) return walk_heap(h,(void *)(uintptr_t)a[1]);
    if (!strcmp(name,"HeapValidate"))
        return a[2] ? find_span(h,a[2])!=NULL : validate_heap(h);
    if (!strcmp(name,"HeapCompact")) {
        // Free and shrink coalesce immediately. Report the largest free run.
        uint32_t largest=0;
        for (span *s=h->available;s;s=s->link)
            if (s->capacity>largest) largest=s->capacity;
        return largest;
    }
    if (!strcmp(name,"HeapAlloc")) return allocate_span(h,NULL,a[1],a[2]);
    span *s=find_span(h,a[2]);
    if (query) return s ? s->requested : UINT32_MAX;
    if (!strcmp(name,"HeapFree")) {
        if (!s) return !a[2];
        release_span(h,s);
        return 1;
    }
    if (!strcmp(name,"HeapReAlloc") && s) return allocate_span(h,s,a[1],a[3]);
    return 0;
}

#include "blocks32.inc"

// DROPFILES uses a 20-byte header followed by a double-NUL list.
// Stay inside the original HGLOBAL even for an unterminated filename.
static uint32_t drop_request(const char *op,const uint32_t *a)
{
    if (!strcmp(op,"DragFinish")) return block_request("GlobalFree",a);
    unsigned size=block_request("GlobalSize",a);
    if (size<21) return 0;
    const uint8_t *p=(void *)(uintptr_t)block_request("GlobalLock",a);
    if (!p) return 0;
    uint32_t pos,wide,result=0,count=0;
    memcpy(&pos,p,4);
    memcpy(&wide,p+16,4);
    unsigned step=wide ? 2 : 1;
    while (pos>=20 && pos<=size-step) {
        unsigned start=pos;
        while (pos<=size-step && (p[pos] || (wide && p[pos+1]))) pos+=step;
        if (pos>size-step) break;
        if (pos==start) {
            if (a[1]==UINT32_MAX) result=count;
            break;
        }
        if (count++==a[1]) {
            result=(pos-start)/step;
            if (a[2] && a[3]) {
                char *out=(void *)(uintptr_t)a[2];
                if (result>=a[3]) result=a[3]-1;
                for (unsigned i=0;i<result;i++,start+=step)
                    out[i]=wide && p[start+1] ? '?' : p[start];
                out[result]=0;
            }
            break;
        }
        pos+=step;
    }
    block_request("GlobalUnlock",a);
    return result;
}

uint32_t guest32_heap(const char *name,const uint32_t *args)
{
    pthread_mutex_lock(&heap_lock);
    uint32_t result=*name=='D' ? drop_request(name,args) : (*name=='L' || !strncmp(name,"Global",6)) ?
        block_request(name,args) : heap_request(name,args);
    pthread_mutex_unlock(&heap_lock);
    return result;
}
