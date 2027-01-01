#include "ini32.inc"
#include <fcntl.h>
#include <limits.h>

// Only replace regular files under the mapped game or player directory.
// Use the same directory for the staging file so rename is atomic.
static int profile_write32(const char *section,const char *key,const char *value,const char *path)
{
    char parent[PATH_MAX],root[PATH_MAX],scratch[PATH_MAX],dummy[2];
    const char *slash=strrchr(path,'/');
    if (!slash || !slash[1] || (size_t)(slash-path)>=sizeof scratch) return 0;
    memcpy(scratch,path,slash-path);
    scratch[slash-path]=0;
    if (!realpath(scratch,parent)) return 0;
    if (!(realpath(shim_root(),root) && kd_below(parent,root,"",dummy,sizeof dummy)) &&
        !(realpath(kd_game_dir(),root) && kd_below(parent,root,"",dummy,sizeof dummy))) return 0;
    if (snprintf(scratch,sizeof scratch,"%s/.profile-XXXXXX",parent)>=(int)sizeof scratch) return 0;
    char *text=NULL;
    size_t size=0;
    struct stat st;
    if (!lstat(path,&st)) {
        if (!S_ISREG(st.st_mode) || st.st_size<0 || st.st_size>4*1024*1024) return 0;
        int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
        if (fd<0) return 0;
        FILE *in=fdopen(fd,"rb");
        if (!in) { close(fd); return 0; }
        size=st.st_size;
        text=malloc(size+1);
        int read_ok=text && fread(text,1,size,in)==size && fgetc(in)==EOF && !ferror(in);
        fclose(in);
        if (!read_ok) { free(text); return 0; }
    } else if (errno!=ENOENT) return 0;
    else if (!key || !value) return 1;
    int fd=mkstemp(scratch);
    if (fd<0) { free(text); return 0; }
    FILE *out=fdopen(fd,"wb");
    int ok=out && edit_ini32(out,text ? text : "",size,section,key,value);
    free(text);
    if (out) {
        if (fflush(out) || fsync(fd)) ok=0;
        if (fclose(out)) ok=0;
    } else close(fd);
    if (ok && !rename(scratch,path)) return 1;
    unlink(scratch);
    return 0;
}

u32 guest32_profile(const char *op,const u32 *a)
{
    (void)op;
    if (!a[0]) return 0; // no cached profiles to flush
    if (!a[3]) { set_last_error(87); return 0; }
    const char *name=(void *)(uintptr_t)a[3];
    if (!*name || strlen(name)>1020) { set_last_error(123); return 0; }
    WCHAR16 *raw=u2w_dup(name),wide[2048];
    kd_GetFullPathNameW_real(raw,2048,(u64)wide,0);
    free(raw);
    char *path=map_path(wide);
    static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    int ok=profile_write32((void *)(uintptr_t)a[0],(void *)(uintptr_t)a[1],(void *)(uintptr_t)a[2],path);
    pthread_mutex_unlock(&lock);
    free(path);
    if (!ok) set_last_error(5);
    return ok;
}
