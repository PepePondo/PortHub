#include <dirent.h>
#include <fnmatch.h>

// Directory searches have a distinct close operation. Keep DIR pointers
// private and return generation-tagged cookies so stale closes fail.
static struct { DIR *dir; char *pattern; u32 id,dots; } searches32[64];
static pthread_mutex_t files32_lock=PTHREAD_MUTEX_INITIALIZER;

static u32 find32(const char *op,const u32 *a)
{
    static unsigned serial;
    int first=!strncmp(op,"FindFirstFile",13),wide=op[strlen(op)-1]=='W';
    unsigned i=0;
    if (first) {
        if (!a[0] || !a[1]) { set_last_error(87); return UINT32_MAX; }
        while (i<64 && searches32[i].dir) ++i;
        if (i==64) { set_last_error(4); return UINT32_MAX; }
        WCHAR16 *w=wide ? (void *)(uintptr_t)a[0] : u2w_dup((char *)(uintptr_t)a[0]);
        // The virtual drive root omits dot entries. Nested directories
        // always expose them, even on Android providers that omit both.
        const WCHAR16 *tail=w;
        if (tail[0] && tail[1]==':') tail+=2;
        int root=*tail=='/' || *tail==92;
        if (root) {
            while (*tail=='/' || *tail==92) tail++;
            for (;*tail;tail++) if (*tail=='/' || *tail==92) root=0;
        }
        searches32[i].dots=root ? 2 : 0;
        char *path=map_path(w);
        if (!wide) free(w);
        char *slash=strrchr(path,'/');
        const char *pattern=slash ? slash+1 : path;
        if (slash) *slash=0;
        DIR *dir=opendir(slash ? path : ".");
        if (!dir) { set_last_error(errno==EACCES ? 5 : 3); free(path); return UINT32_MAX; }
        searches32[i].pattern=strdup(!strcmp(pattern,"*.*") ? "*" : pattern);
        free(path);
        if (!searches32[i].pattern) { closedir(dir); set_last_error(8); return UINT32_MAX; }
        searches32[i].dir=dir;
        searches32[i].id=0xb4000000u|(++serial&0xffffff);
    } else {
        while (i<64 && (!searches32[i].dir || searches32[i].id!=a[0])) ++i;
        if (i==64) { set_last_error(6); return 0; }
    }
    DIR *dir=searches32[i].dir;
    if (strcmp(op,"FindClose")) {
        u8 *out=(void *)(uintptr_t)a[1];
        if (!out) { set_last_error(87); return 0; }
        for (;;) {
            const char *name;
            if (searches32[i].dots<2) name=searches32[i].dots++ ? ".." : ".";
            else {
                struct dirent *entry=readdir(dir);
                if (!entry) break;
                name=entry->d_name;
                if (!strcmp(name,".") || !strcmp(name,"..")) continue;
            }
            struct stat st;
            if (fnmatch(searches32[i].pattern,name,FNM_CASEFOLD) ||
                strlen(name)>=260 || fstatat(dirfd(dir),name,&st,0)) continue;
            memset(out,0,wide ? 592 : 320);
            u32 attrs=S_ISDIR(st.st_mode) ? 16 : 128;
            memcpy(out,&attrs,4);
            time_t times[]={st.st_ctime,st.st_atime,st.st_mtime};
            for (unsigned j=0;j<3;j++) {
                u64 stamp=(times[j]+11644473600LL)*10000000ULL;
                memcpy(out+4+8*j,&stamp,8);
            }
            u32 sizes[]={(u64)st.st_size>>32,(u32)st.st_size};
            memcpy(out+28,sizes,8);
            if (wide) u2w(name,(WCHAR16 *)(out+44),259);
            else strcpy((char *)out+44,name);
            return first ? searches32[i].id : 1;
        }
        set_last_error(first ? 2 : 18);
        if (!first) return 0;
    }
    closedir(dir);
    free(searches32[i].pattern);
    searches32[i].dir=NULL;
    return first ? UINT32_MAX : 1;
}

static u32 volume32(const u32 *a)
{
    const char *root=(void *)(uintptr_t)a[0];
    if (root && strcasecmp(root,"C:\\") && strcasecmp(root,"C:/")) {
        set_last_error(15);
        return 0;
    }
    if ((a[1] && a[2]<sizeof "Game") || (a[6] && a[7]<sizeof "Android")) {
        set_last_error(234);
        return 0;
    }
    struct stat st;
    if (stat(kd_game_dir(),&st)) { set_last_error(3); return 0; }
    if (a[1]) strcpy((void *)(uintptr_t)a[1],"Game");
    if (a[3]) *(u32 *)(uintptr_t)a[3]=(u32)st.st_dev;
    if (a[4]) *(u32 *)(uintptr_t)a[4]=255;
    if (a[5]) *(u32 *)(uintptr_t)a[5]=6; // case preserved, Unicode
    if (a[6]) strcpy((void *)(uintptr_t)a[6],"Android");
    return 1;
}

static u32 fullpath32(const u32 *a)
{
    const char *src=(void *)(uintptr_t)a[0];
    if (!src || !*src) { set_last_error(123); return 0; }
    char cwd[1024];
    kd_win_cwd(cwd,sizeof cwd);
    if (strlen(src)+3+(src[1]==':' || *src=='\\' || *src=='/' ? 0 : strlen(cwd))>=2048) {
        set_last_error(206);
        return 0;
    }
    WCHAR16 *name=u2w_dup(src),wide[2048];
    kd_GetFullPathNameW_real(name,2048,(u64)wide,0);
    free(name);
    char *path=w2u(wide,-1);
    u32 length=strlen(path);
    if (!a[2] || length>=a[1]) { free(path); return length+1; }
    memcpy((void *)(uintptr_t)a[2],path,length+1);
    if (a[3]) {
        char *slash=strrchr(path,'\\');
        *(u32 *)(uintptr_t)a[3]=slash && slash[1] ? a[2]+(slash+1-path) : 0;
    }
    free(path);
    return length;
}

u32 guest32_files(const char *op,const u32 *a)
{
    if (!strcmp(op,"GetFullPathNameA")) return fullpath32(a);
    if (!strcmp(op,"GetVolumeInformationA")) return volume32(a);
    if (!strcmp(op,"FlushFileBuffers")) {
        hobj_t *o=h_get(a[0]);
        if (!o || o->type!=H_FILE) { set_last_error(6); return 0; }
        if (fsync(o->fd)) { set_last_error(errno==ENOSPC ? 112 : 29); return 0; }
        return 1;
    }
    pthread_mutex_lock(&files32_lock);
    u32 result;
    if (!strncmp(op,"Find",4)) result=find32(op,a);
    else {
        static u32 assigned[3],handles[3];
        unsigned index=0u-10-a[0];
        if (index>=3) { set_last_error(87); result=*op=='G' ? UINT32_MAX : 0; }
        else if (*op=='S') {
            handles[index]=a[1];
            assigned[index]=1;
            result=1;
        } else if (assigned[index]) result=handles[index];
        else {
            u64 (*get)(u64)=find_fn("kernel32.dll","GetStdHandle");
            result=get ? get(a[0]) : UINT32_MAX;
        }
    }
    pthread_mutex_unlock(&files32_lock);
    return result;
}
