#include <fcntl.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>

static char *path32(u32 value,int wide)
{
    if (wide) return map_path((WCHAR16 *)(uintptr_t)value);
    WCHAR16 *w=u2w_dup((char *)(uintptr_t)value);
    char *path=map_path(w);
    free(w);
    return path;
}

static u32 path_error32(int err)
{
    set_last_error(err==ENOENT ? 2 : err==ENOTDIR ? 3 : err==EEXIST ? 183 :
        err==ENOTEMPTY ? 145 : err==ENOSPC ? 112 : err==EXDEV ? 17 : 5);
    return 0;
}

static u32 temp_file32(const u32 *a,int wide)
{
    if (!a[0] || !a[3]) { set_last_error(87); return 0; }
    char *dir=wide ? w2u((WCHAR16 *)(uintptr_t)a[0],-1) : strdup((char *)(uintptr_t)a[0]);
    char *prefix=!a[1] ? strdup("") : wide ? w2u((WCHAR16 *)(uintptr_t)a[1],-1) :
        strdup((char *)(uintptr_t)a[1]);
    static _Atomic unsigned sequence;
    unsigned id=a[2]&65535;
    char name[260];
    size_t len=strlen(dir);
    const char *sep=len && (dir[len-1]=='\\' || dir[len-1]=='/') ? "" : "\\";
    for (unsigned tries=0;tries<65535;tries++) {
        if (!a[2]) id=atomic_fetch_add(&sequence,1)%65535+1;
        if (!len || snprintf(name,sizeof name,"%s%s%.3s%04x.tmp",dir,sep,prefix,id)>=(int)sizeof name) {
            set_last_error(206); break;
        }
        WCHAR16 *w=u2w_dup(name);
        if (!a[2]) {
            char *path=map_path(w);
            int fd=open(path,O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC,0600),err=errno;
            free(path);
            if (fd<0) {
                free(w);
                path_error32(err);
                if (err==EEXIST) continue;
                break;
            }
            close(fd);
        }
        if (wide) {
            WCHAR16 *dst=(void *)(uintptr_t)a[3];
            dst[u2w(name,dst,259)]=0;
        } else strcpy((void *)(uintptr_t)a[3],name);
        free(w); free(dir); free(prefix);
        return id;
    }
    free(dir); free(prefix);
    return 0;
}

u32 guest32_paths(const char *op,const u32 *a)
{
    int wide=op[strlen(op)-1]=='W';
    if (!strcmp(op,"GetLogicalDrives")) return 4;
    if (!strncmp(op,"GetDriveType",12)) {
        if (!a[0]) return 3;
        char *root=wide ? w2u((WCHAR16 *)(uintptr_t)a[0],-1) : strdup((char *)(uintptr_t)a[0]);
        int fixed=!strcasecmp(root,"C:\\") || !strcasecmp(root,"C:/");
        free(root);
        return fixed ? 3 : 1;
    }
    if (!strcmp(op,"GetDiskFreeSpaceA")) {
        if (a[0] && strcasecmp((char *)(uintptr_t)a[0],"C:\\")) { set_last_error(15); return 0; }
        struct statvfs v;
        if (statvfs(kd_game_dir(),&v)) return path_error32(errno);
        if (a[1]) *(u32 *)(uintptr_t)a[1]=v.f_frsize/512;
        if (a[2]) *(u32 *)(uintptr_t)a[2]=512;
        if (a[3]) *(u32 *)(uintptr_t)a[3]=v.f_bavail>UINT32_MAX ? UINT32_MAX : v.f_bavail;
        if (a[4]) *(u32 *)(uintptr_t)a[4]=v.f_blocks>UINT32_MAX ? UINT32_MAX : v.f_blocks;
        return 1;
    }
    if (!strncmp(op,"GetTempFileName",15)) return temp_file32(a,wide);
    if (!strcmp(op,"GetTempPathA") || !strncmp(op,"GetCurrentDirectory",19)) {
        char buf[1024];
        if (op[3]=='T') {
            strcpy(buf,"C:\\tmp\\");
            char *dir=map_path((WCHAR16[]){'C',':','\\','t','m','p',0});
            int rc=mkdir(dir,0700),err=errno;
            free(dir);
            if (rc && err!=EEXIST) return path_error32(err);
        } else kd_win_cwd(buf,sizeof buf);
        size_t n=wide ? u2w(buf,NULL,0) : strlen(buf);
        if (a[0]<=n || !a[1]) return n+1;
        if (wide) {
            WCHAR16 *dst=(void *)(uintptr_t)a[1];
            u2w(buf,dst,n);
            dst[n]=0;
        } else memcpy((void *)(uintptr_t)a[1],buf,n+1);
        return n;
    }
    if (!strcmp(op,"GetFullPathNameW")) {
        if (!a[0]) { set_last_error(87); return 0; }
        WCHAR16 buf[2048];
        kd_GetFullPathNameW_real((void *)(uintptr_t)a[0],2048,(u64)buf,0);
        unsigned n=0,off=0;
        while (buf[n]) { if (buf[n]=='\\') off=n+1; n++; }
        if (n>=a[1] || !a[2]) return n+1;
        memcpy((void *)(uintptr_t)a[2],buf,2*(n+1));
        if (a[3]) *(u32 *)(uintptr_t)a[3]=off<n ? a[2]+2*off : 0;
        return n;
    }
    int attr=!strncmp(op,"GetFileAttributes",17);
    if (!a[0]) { set_last_error(87); return attr ? UINT32_MAX : 0; }
    char *path=path32(a[0],wide);
    int rc=-1;
    struct stat st;
    if (attr || !strncmp(op,"SetFileAttributes",17)) {
        rc=stat(path,&st);
        if (!rc && !attr) {
            if (a[1]&~(1u|16u|32u|128u)) { errno=ENOTSUP; rc=-1; }
            else rc=chmod(path,a[1]&1 ? st.st_mode&~0222 : st.st_mode|0200);
        }
    } else if (!strncmp(op,"MoveFile",8)) {
        if (!a[1]) errno=EINVAL;
        else {
            char *dest=path32(a[1],wide);
            // MoveFile must never replace an existing destination.
            static pthread_mutex_t move_lock=PTHREAD_MUTEX_INITIALIZER;
            pthread_mutex_lock(&move_lock);
            rc=syscall(SYS_renameat2,AT_FDCWD,path,AT_FDCWD,dest,1);
            if (rc && (errno==EINVAL || errno==EOPNOTSUPP || errno==ENOSYS)) {
                // Android shared storage can reject RENAME_NOREPLACE.
                // Serialize guest moves and refuse even dangling links.
                if (!lstat(dest,&st)) errno=EEXIST;
                else if (errno==ENOENT) rc=rename(path,dest);
            }
            int err=errno;
            pthread_mutex_unlock(&move_lock);
            free(dest);
            errno=err;
        }
    } else if (*op=='D') rc=unlink(path);
    else if (*op=='R') rc=rmdir(path);
    else if (*op=='C') rc=mkdir(path,0700);
    else rc=chdir(path);
    int err=errno;
    free(path);
    if (rc) { path_error32(err); return attr ? UINT32_MAX : 0; }
    return attr ? (S_ISDIR(st.st_mode) ? 16 : 32) | ((st.st_mode&0222) ? 0 : 1) : 1;
}

// _tempnam returns a CRT-owned name without creating a file. Do not read
// Android TMP or leak an absolute host directory into the guest.
extern u32 guest32_heap(const char *,const u32 *);
u32 guest32_temp(const char *op,const u32 *a)
{
    (void)op;
    const char *prefix=a[1] ? (void *)(uintptr_t)a[1] : "";
    if (strpbrk(prefix,"\\/") || strlen(prefix)>128) return 0;
    u32 heap=guest32_heap("GetProcessHeap",NULL);
    u32 p=guest32_heap("HeapAlloc",(u32[]){heap,0,520});
    if (!p) return 0;
    char *out=(void *)(uintptr_t)p;
    const char *dir=(void *)(uintptr_t)a[0];
    if (!dir || !*dir) {
        if (!guest32_paths("GetTempPathA",(u32[]){260,p+260})) goto fail;
        dir=out+260;
    }
    size_t len=strlen(dir);
    const char *sep=dir[len-1]=='\\' || dir[len-1]=='/' ? "" : "\\";
    static _Atomic unsigned seq;
    for (int i=0;i<256;i++) {
        if (snprintf(out,260,"%s%s%s%08x.tmp",dir,sep,prefix,atomic_fetch_add(&seq,1))>=260) break;
        char *path=path32(p,0);
        struct stat st;
        int available=lstat(path,&st) && errno==ENOENT;
        free(path);
        if (available) return p;
    }
fail:
    guest32_heap("HeapFree",(u32[]){heap,0,p});
    return 0;
}
