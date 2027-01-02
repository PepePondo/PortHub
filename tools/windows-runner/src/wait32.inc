// PE32 entry points share the runner's handle namespace and condition
// variable. The native wait function takes eight-byte handle slots.
u32 guest32_sync(const char *name,const u32 *a)
{
    if (*name=='C' || *name=='O') {
        // Names live only inside this guest. Open and duplicate references
        // share the existing handle table's refcount and signal state.
        int create=*name=='C',event=strstr(name,"Event")!=NULL;
        int sem=strstr(name,"Semaphore")!=NULL;
        int type=event ? H_EVENT : sem ? H_SEM : H_MUTEX;
        if (sem && create && ((int32_t)a[2]<=0 || a[1]>a[2])) { set_last_error(87); return 0; }
        const void *raw=(void *)(uintptr_t)a[create && (event || sem) ? 3 : 2];
        if (!create && !raw) { set_last_error(87); return 0; }
        char *key=NULL;
        if (raw) {
            key=name[strlen(name)-1]=='W' ? w2u(raw,-1) : strdup(raw);
            if (!key) { set_last_error(8); return 0; }
            if (strlen(key)>1040) { free(key); set_last_error(206); return 0; }
        }
        u32 fresh=create ? h_new(type) : 0;
        u32 result=0,error=create ? 8 : 2;
        pthread_mutex_lock(&hlock);
        if (key) for (unsigned i=1;i<MAXH;i++) {
            if (!sync_names32[i] || strcmp(key,sync_names32[i])) continue;
            if (htab[i].type!=type) error=6;
            else {
                htab[i].refs++;
                result=i*4;
                error=create ? 183 : 0;
            }
            break;
        }
        if (fresh && !result && error!=6) {
            hobj_t *o=h_get(fresh);
            if (event) { o->manual=!!a[1]; o->signaled=!!a[2]; }
            else if (sem) { o->count=a[1]; o->max=a[2]; }
            else if (a[1]) { o->owner=GetCurrentThreadId(); o->count=1; }
            sync_names32[fresh/4]=key;
            key=NULL;
            result=fresh;
            error=0;
        }
        pthread_mutex_unlock(&hlock);
        if (fresh && result!=fresh) h_close(fresh);
        free(key);
        set_last_error(error);
        return result;
    }
    if (!strcmp(name,"ReleaseSemaphore")) {
        pthread_mutex_lock(&hlock);
        hobj_t *o=h_get(a[0]);
        unsigned error=0;
        if (!o || o->type!=H_SEM) error=6;
        else if ((int32_t)a[1]<=0) error=87;
        else if (a[1]>o->max-o->count) error=298;
        else {
            if (a[2]) *(u32 *)(uintptr_t)a[2]=o->count;
            o->count+=a[1];
            pthread_cond_broadcast(&hcond);
        }
        pthread_mutex_unlock(&hlock);
        if (error) set_last_error(error);
        return !error;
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
    if (!strcmp(name,"WaitForSingleObjectEx")) {
        u64 h=a[0]==0xfffffffeu ? (u64)-2 : a[0];
        if (!h_get(h)) { set_last_error(6); return UINT32_MAX; }
        return wait_multi(1,&h,0,a[1],a[2]!=0);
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
    int alertable=!strcmp(name,"WaitForMultipleObjectsEx") && a[4];
    return wait_multi(a[0],handles,a[2]!=0,a[3],alertable);
}
