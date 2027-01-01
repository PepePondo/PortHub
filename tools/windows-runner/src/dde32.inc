// DDE parameter packing for messages within the guest. Messages with
// two pointer-sized fields need an opaque pair rather than two WORDs.
// Never interpret a supplied lParam as a host address.
typedef struct { uint32_t handle,low,high; } pair32;
static pair32 pairs32[128];
static uint32_t serial32;
static pthread_mutex_t pair_lock32=PTHREAD_MUTEX_INITIALIZER;

static int paired32(uint32_t msg)
{
    return msg==0x3e2 || msg==0x3e4 || msg==0x3e5 || msg==0x3e7;
}

static uint32_t pack32(uint32_t msg,uint32_t lo,uint32_t hi,pair32 *reuse)
{
    if (!paired32(msg)) return msg==0x3e8 ? hi : (lo&65535)|(hi<<16);
    if (!reuse) {
        for (unsigned i=0;i<128;i++) if (!pairs32[i].handle) {
            reuse=pairs32+i;
            reuse->handle=0x70000000|((++serial32&0xfffff)<<7)|i;
            break;
        }
    }
    if (!reuse) return 0;
    reuse->low=lo; reuse->high=hi;
    return reuse->handle;
}

static uint32_t dde_locked32(const char *name,const uint32_t *a)
{
    if (!strcmp(name,"PackDDElParam")) return pack32(a[0],a[1],a[2],NULL);
    int reuse=name[0]=='R';
    uint32_t msg=reuse ? a[1] : a[0],value=reuse ? a[0] : a[1];
    pair32 *p=NULL;
    if (paired32(msg)) {
        p=pairs32+(value&127);
        if (!value || p->handle!=value) return 0;
    }
    if (name[0]=='U') {
        uint32_t lo=p ? p->low : msg==0x3e8 ? 0 : value&65535;
        uint32_t hi=p ? p->high : msg==0x3e8 ? value : value>>16;
        if (a[2]) *(uint32_t *)(uintptr_t)a[2]=lo;
        if (a[3]) *(uint32_t *)(uintptr_t)a[3]=hi;
        return 1;
    }
    if (p && (!reuse || !paired32(a[2]))) p->handle=0;
    return reuse ? pack32(a[2],a[3],a[4],p) : 1;
}

static uint32_t dde_request32(const char *name,const uint32_t *a)
{
    pthread_mutex_lock(&pair_lock32);
    uint32_t result=dde_locked32(name,a);
    pthread_mutex_unlock(&pair_lock32);
    return result;
}
