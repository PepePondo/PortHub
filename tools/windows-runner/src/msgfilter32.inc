// Only WH_GETMESSAGE on this guest thread's own queue. Nothing is
// registered with Android. A callback may remove itself, dispatch a
// nested message or forward to the next older still-live registration.
typedef struct { u32 handle,proc; } filter32;
static _Thread_local filter32 filters32[16];
static _Thread_local u32 filter_limit32;
static _Atomic u32 next_filter32;

static u32 forward_filter32(u32 code,u32 remove,u32 message)
{
    u32 before=filter_limit32;
    filter32 next={0};
    for (unsigned i=0;i<16;i++) {
        filter32 f=filters32[i];
        if (f.handle<before && f.handle>next.handle) next=f;
    }
    if (!next.handle) return 0;
    filter_limit32=next.handle;
    u32 result=guest32_notify(next.proc,code,remove,message);
    filter_limit32=before;
    return result;
}

static void filter_message32(u32 remove,u32 message)
{
    u32 saved=filter_limit32;
    filter_limit32=UINT32_MAX;
    forward_filter32(0,remove,message);
    filter_limit32=saved;
}

static u32 filter_request32(const char *name,const u32 *a,u32 tid)
{
    if (!strcmp(name,"CallNextHookEx")) return forward_filter32(a[1],a[2],a[3]);
    if (!strcmp(name,"UnhookWindowsHookEx")) {
        for (unsigned i=0;i<16;i++) if (a[0] && filters32[i].handle==a[0]) {
            filters32[i]=(filter32){0};
            return 1;
        }
        return 0;
    }
    if (a[0]!=3 || a[1]<65536 || !tid || a[3]!=tid) return 0;
    for (unsigned i=0;i<16;i++) if (!filters32[i].handle) {
        u32 serial=atomic_fetch_add(&next_filter32,1);
        if (serial>=0x0fffffff) return 0;
        filters32[i]=(filter32){0x60000000+serial,a[1]};
        return filters32[i].handle;
    }
    return 0;
}
