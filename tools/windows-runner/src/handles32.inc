#include <sys/ioctl.h>

// Mapping handles own descriptors. The active views remain valid after
// CloseHandle. Never truncate a high host address or replace another map.
extern int guest32_track_internal(void *,size_t);
extern void guest32_update_internal(void *,int);
extern void guest32_unmap(void *,size_t);
static struct { void *base; size_t bytes; } views32[256];
static pthread_mutex_t view_lock32=PTHREAD_MUTEX_INITIALIZER;

static u32 view32(const char *op,const u32 *a)
{
    if (*op=='U') {
        for (unsigned i=0;i<256;i++) if (a[0] && (uintptr_t)views32[i].base==a[0]) {
            guest32_unmap(views32[i].base,views32[i].bytes);
            views32[i].base=NULL;
            return 1;
        }
        set_last_error(487); return 0;
    }
    hobj_t *o=h_get(a[0]);
    if (!o || o->type!=H_MAPPING) { set_last_error(6); return 0; }
    u64 off=((u64)a[2]<<32)|a[3];
    int copy=a[1]==1,write=(a[1]&2)!=0;
    if (off>=o->size || off%65536 || (a[4] && a[4]>o->size-off)) { set_last_error(87); return 0; }
    if (write && o->count!=4) { set_last_error(5); return 0; }
    size_t len=a[4] ? a[4] : o->size-off;
    if (len>0x70000000u) { set_last_error(8); return 0; }
    unsigned slot=0;
    while (slot<256 && views32[slot].base) slot++;
    int prot=PROT_READ|((copy || write) ? PROT_WRITE : 0);
    for (uintptr_t hint=0x10000000;slot<256 && hint+len<=0x80000000;hint+=0x1000000) {
        void *p=mmap((void *)hint,len,prot,copy ? MAP_PRIVATE : MAP_SHARED,o->fd,off);
        if (p==MAP_FAILED) return path_error32(errno);
        if ((uintptr_t)p>=65536 && (uintptr_t)p<=0x80000000-len && !((uintptr_t)p%65536) &&
            guest32_track_internal(p,len)) {
            if (!write && !copy) guest32_update_internal(p,2);
            views32[slot].base=p;
            views32[slot].bytes=len;
            return (uintptr_t)p;
        }
        munmap(p,len);
    }
    set_last_error(8);
    return 0;
}

static u32 mapping32(const u32 *a)
{
    if (a[5] || (a[2]!=2 && a[2]!=4 && a[2]!=8)) { set_last_error(50); return 0; }
    u64 size=((u64)a[3]<<32)|a[4];
    int fd;
    if (a[0]==UINT32_MAX) {
        if (!size || size>0x70000000) { set_last_error(87); return 0; }
        fd=syscall(SYS_memfd_create,"guest32",MFD_CLOEXEC);
    } else {
        hobj_t *src=h_get(a[0]);
        if (!src || src->type!=H_FILE) { set_last_error(6); return 0; }
        fd=dup(src->fd);
    }
    if (fd<0) return path_error32(errno);
    struct stat st;
    if (fstat(fd,&st) || !S_ISREG(st.st_mode)) { close(fd); set_last_error(6); return 0; }
    if (!size) size=st.st_size;
    if (!size || size>INT64_MAX) { close(fd); set_last_error(1006); return 0; }
    if (size>(u64)st.st_size && ((a[0]!=UINT32_MAX && a[2]!=4) || ftruncate(fd,size))) {
        close(fd); set_last_error(5); return 0;
    }
    u32 h=h_new(H_MAPPING);
    hobj_t *m=h_get(h);
    if (!m) { close(fd); set_last_error(4); return 0; }
    m->fd=fd; m->size=size; m->count=a[2];
    return h;
}

u32 guest32_handles(const char *op,const u32 *a)
{
    int transfer=!strcmp(op,"ReadFile") || !strcmp(op,"WriteFile");
    if (transfer && !a[4]) {
        u64 (*sync_io)(u64,u64,u64,u64,u64)=find_fn("kernel32.dll",op);
        if (!sync_io) { set_last_error(127); return 0; }
        return sync_io(a[0],a[1],a[2],a[3],0);
    }
    if (!strcmp(op,"CreateFileMappingA")) return mapping32(a);
    if (!strcmp(op,"MapViewOfFile") || !strcmp(op,"UnmapViewOfFile")) {
        pthread_mutex_lock(&view_lock32);
        u32 result=view32(op,a);
        pthread_mutex_unlock(&view_lock32);
        return result;
    }
    if (!strcmp(op,"DuplicateHandle")) {
        if (a[0]!=UINT32_MAX || a[2]!=UINT32_MAX || !a[3]) { set_last_error(87); return 0; }
        u64 out=0,src=a[1]>=UINT32_MAX-1 ? (u64)(int64_t)(int32_t)a[1] : a[1];
        u64 (*duplicate)(u64,u64,u64,u64,u64,u64,u64)=find_fn("kernel32.dll",op);
        if (!duplicate || !duplicate(-1,src,-1,(u64)&out,a[4],a[5],a[6])) return 0;
        *(u32 *)(uintptr_t)a[3]=out;
        return 1;
    }
    if (!strcmp(op,"CreatePipe")) {
        if (!a[0] || !a[1]) { set_last_error(87); return 0; }
        int fds[2];
        if (syscall(SYS_pipe2,fds,O_CLOEXEC)) return path_error32(errno);
        u32 r=h_new(H_FILE),w=h_new(H_FILE);
        if (!r || !w) {
            if (r) h_close(r);
            if (w) h_close(w);
            close(fds[0]); close(fds[1]);
            set_last_error(4); return 0;
        }
        h_get(r)->fd=fds[0]; h_get(w)->fd=fds[1];
        *(u32 *)(uintptr_t)a[0]=r; *(u32 *)(uintptr_t)a[1]=w;
        return 1;
    }
    hobj_t *o=h_get(a[0]);
    if (!o || o->type!=H_FILE) { set_last_error(6); return 0; }
    int fd=o->fd;
    // Complete positional disk I/O inline. The PE32 OVERLAPPED has two
    // DWORD status fields, a split 64-bit offset and a 32-bit event.
    if (transfer) {
        u32 *ov=(void *)(uintptr_t)a[4];
        u32 event=ov[4]&~1u;
        hobj_t *signal=event ? h_get(event) : NULL;
        if (event && (!signal || signal->type!=H_EVENT)) { set_last_error(6); return 0; }
        u64 (*notify)(u64)=event ? find_fn("kernel32.dll","SetEvent") : NULL;
        if (event && !notify) { set_last_error(127); return 0; }
        off_t pos=(off_t)(((u64)ov[3]<<32)|ov[2]);
        void *data=(void *)(uintptr_t)a[1];
        ssize_t n;
        do {
            n=*op=='R' ? pread(fd,data,a[2],pos) : pwrite(fd,data,a[2],pos);
        } while (n<0 && errno==EINTR);
        int err=errno,eof=!n && a[2] && *op=='R';
        ov[1]=n<0 ? 0 : (u32)n;
        if (a[3]) memcpy((void *)(uintptr_t)a[3],ov+1,4);
        ov[0]=n<0 ? 0xc0000001u : eof ? 0xc0000011u : 0;
        if (notify) notify(event);
        if (eof) { set_last_error(38); return 0; }
        return n<0 ? path_error32(err) : 1;
    }
    if (!strcmp(op,"GetOverlappedResult")) {
        const u32 *ov=(void *)(uintptr_t)a[1];
        if (!ov || !a[2]) { set_last_error(87); return 0; }
        if (ov[0]==0x103) { set_last_error(996); return 0; }
        memcpy((void *)(uintptr_t)a[2],ov+1,4);
        if (ov[0]) { set_last_error(ov[0]==0xc0000011u ? 38 : 31); return 0; }
        return 1;
    }
    if (!strcmp(op,"PeekNamedPipe")) {
        if (a[1] && a[2]) { set_last_error(50); return 0; }
        int n=0;
        if (ioctl(fd,FIONREAD,&n)) return path_error32(errno);
        for (int i=3;i<6;i++) if (a[i]) *(u32 *)(uintptr_t)a[i]=i==4 ? n : 0;
        return 1;
    }
    if (!strcmp(op,"SetEndOfFile")) {
        off_t end=lseek(fd,0,SEEK_CUR);
        return end<0 || ftruncate(fd,end) ? path_error32(errno) : 1;
    }
    if (!strcmp(op,"LockFile") || !strcmp(op,"UnlockFile")) {
        struct flock f={.l_type=*op=='L' ? F_WRLCK : F_UNLCK,.l_whence=SEEK_SET,
            .l_start=((u64)a[2]<<32)|a[1],.l_len=((u64)a[4]<<32)|a[3]};
        if (!f.l_len || f.l_len<0 || f.l_start<0) { set_last_error(87); return 0; }
        if (fcntl(fd,F_SETLK,&f)) { set_last_error(33); return 0; }
        return 1;
    }
    if (!strcmp(op,"SetFileTime")) {
        if (a[1]) { set_last_error(50); return 0; }
        struct timespec ts[2]={{0,UTIME_OMIT},{0,UTIME_OMIT}};
        for (int i=0;i<2;i++) if (a[2+i]) {
            u64 t;
            memcpy(&t,(void *)(uintptr_t)a[2+i],8);
            if (!t || t==UINT64_MAX) continue;
            ts[i].tv_sec=(int64_t)(t/10000000)-11644473600LL;
            ts[i].tv_nsec=t%10000000*100;
        }
        return futimens(fd,ts) ? path_error32(errno) : 1;
    }
    struct stat st;
    int time_only=!strcmp(op,"GetFileTime");
    if ((!time_only && !a[1]) || fstat(fd,&st)) { set_last_error(6); return 0; }
    u32 info[13]={S_ISDIR(st.st_mode) ? 16 : 32};
    struct timespec times[]={st.st_ctim,st.st_atim,st.st_mtim};
    for (unsigned i=0;i<3;i++) {
        u64 stamp=(times[i].tv_sec+11644473600LL)*10000000ULL+times[i].tv_nsec/100;
        if (time_only) {
            if (a[i+1]) memcpy((void *)(uintptr_t)a[i+1],&stamp,8);
        } else memcpy(info+1+i*2,&stamp,8);
    }
    if (time_only) return 1;
    info[7]=st.st_dev; info[8]=(u64)st.st_size>>32; info[9]=st.st_size;
    info[10]=st.st_nlink; info[11]=(u64)st.st_ino>>32; info[12]=st.st_ino;
    memcpy((void *)(uintptr_t)a[1],info,sizeof info);
    return 1;
}
