// PE32 entry points share the runner's handle namespace and condition
// variable. The native wait function takes eight-byte handle slots.
u32 guest32_sync(const char *name,const u32 *a)
{
    if (!strncmp(name,"CreateMutex",11)) {
        // Named object sharing is not implemented. Don't give two callers
        // unrelated locks for the same name.
        if (a[2]) { set_last_error(50); return 0; }
        u64 h=h_new(H_MUTEX);
        hobj_t *o=h_get(h);
        if (!o) { set_last_error(8); return 0; }
        if (a[1]) { o->owner=GetCurrentThreadId(); o->count=1; }
        return h;
    }
    if (!strcmp(name,"ReleaseMutex")) {
        pthread_mutex_lock(&hlock);
        hobj_t *o=h_get(a[0]);
        unsigned error=0;
        if (!o || o->type!=H_MUTEX) error=6;
        else if (o->owner!=GetCurrentThreadId()) error=288;
        else if (!--o->count) {
            o->owner=0;
            pthread_cond_broadcast(&hcond);
        }
        pthread_mutex_unlock(&hlock);
        if (error) set_last_error(error);
        return !error;
    }
    u64 handles[64];
    if (!a[0] || a[0]>64 || !a[1]) { set_last_error(87); return UINT32_MAX; }
    const u32 *guest_handles=(const u32 *)(uintptr_t)a[1];
    for (unsigned i=0;i<a[0];i++) {
        u32 h=guest_handles[i];
        handles[i]=h==0xfffffffeu ? (u64)-2 : h;
        hobj_t *o=h_get(handles[i]);
        if (!o || (o->type!=H_EVENT && o->type!=H_THREAD &&
                   o->type!=H_MUTEX && o->type!=H_SEM)) {
            set_last_error(6);
            return UINT32_MAX;
        }
        if (a[2]) for (unsigned j=0;j<i;j++)
            if (handles[i]==handles[j]) { set_last_error(87); return UINT32_MAX; }
    }
    return wait_multi(a[0],handles,a[2]!=0,a[3],0);
}
