// PE32 game libraries. All module operations run under the recursive
// loader lock, including callbacks that re-enter GetProcAddress.
#include "pe32.h"
#include <dirent.h>
#include <limits.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#endif

extern const char *kd_game_dir(void);
extern void guest32_unmap(void *,size_t);
extern int guest32_track_image(void *,size_t);
extern uint32_t guest32_notify(uint32_t,uint32_t,uint32_t,uint32_t);
extern uint32_t guest32_missing(const char *,const char *);
enum { MAX_DLL=96 };
typedef struct {
    char name[260], path[300];
    uint8_t *base;
    pe32_info pe;
    pe32_tls tls;
    unsigned refs, attached, failed, pinned, skip_threads;
} image32;
typedef struct tls_thread {
    uint32_t *slots;
    struct tls_thread *next;
} tls_thread;
static _Thread_local tls_thread local;
static tls_thread *threads;
static image32 images[MAX_DLL], *order[MAX_DLL];
static unsigned used, ordered;
static pthread_once_t init_once=PTHREAD_ONCE_INIT;
static void init_mutex(void)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr,PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&module_lock,&attr);
    pthread_mutexattr_destroy(&attr);
}
static void enter_loader(void)
{
    pthread_once(&init_once,init_mutex);
    pthread_mutex_lock(&module_lock);
}

static image32 *by_handle(uint32_t h)
{
    for (unsigned i=0;i<used;i++)
        if (!images[i].failed && (images[i].refs || images[i].pinned) && (uintptr_t)images[i].base==h && h) return images+i;
    return NULL;
}

static int prepare_tls(image32 *m,tls_thread *t)
{
    unsigned i=m-images;
    size_t n=m->tls.size+m->tls.zeros;
    if (!n || t->slots[i]) return 1;
    void *mem=guest32_low(0x62000000,n);
    if (!mem) return 0;
    if (m->tls.size) memcpy(mem,m->tls.data,m->tls.size);
    t->slots[i]=(uintptr_t)mem;
    return 1;
}

static int notify_image(image32 *m,unsigned reason)
{
    if ((reason==2 || reason==3) && m->skip_threads) return 1;
    uint32_t base=(uintptr_t)m->base;
    for (unsigned i=0;i<m->tls.count;i++)
        guest32_notify(m->tls.callbacks[i],base,reason,0);
    return !m->pe.dll || !m->pe.entry ||
        guest32_notify(base+m->pe.entry,base,reason,0) || reason!=1;
}

static int attach_pending(void)
{
    for (unsigned i=0;i<ordered;i++) {
        image32 *m=order[i];
        if (m->attached || m->failed || (!m->pinned && !m->refs)) continue;
        m->skip_threads=0;
        m->attached=1;
        if (!notify_image(m,1)) {
            m->failed=1;
            m->attached=0;
            fprintf(stderr,"[i386] DllMain rejected %.100s\n",m->name);
            return 0;
        }
    }
    return 1;
}

static int finish_image(image32 *m)
{
    if (!pe32_get_tls(m->base,&m->pe,&m->tls)) return 0;
    if (m->tls.index) {
        uint32_t index=m-images;
        memcpy(m->tls.index,&index,4);
        for (tls_thread *t=threads;t;t=t->next) if (!prepare_tls(m,t)) return 0;
    }
    if (!guest32_track_image(m->base,m->pe.size)) return 0;
    order[ordered++]=m;
    return 1;
}

int guest32_start_tls(uint32_t *slots,int child)
{
    enter_loader();
    local=(tls_thread){slots,threads};
    threads=&local;
    int ok=1;
    for (unsigned i=0;i<ordered;i++)
        if (!prepare_tls(order[i],&local)) { ok=0; break; }
    if (ok && !child) ok=attach_pending();
    else if (ok) {
        unsigned count=ordered;
        for (unsigned i=0;i<count;i++)
            if (order[i]->attached) notify_image(order[i],2);
    }
    pthread_mutex_unlock(&module_lock);
    return ok;
}

void guest32_end_tls(int reason)
{
    enter_loader();
    for (unsigned i=ordered;i;i--) {
        image32 *m=order[i-1];
        if (m->attached) {
            if (!reason) m->attached=0;
            notify_image(m,reason);
        }
    }
    tls_thread **link=&threads;
    while (*link && *link!=&local) link=&(*link)->next;
    if (*link) *link=local.next;
    for (unsigned i=0;i<used;i++) if (local.slots[i])
        guest32_unmap((void *)(uintptr_t)local.slots[i],images[i].tls.size+images[i].tls.zeros);
    local.slots=NULL;
    pthread_mutex_unlock(&module_lock);
}

int guest32_in_library(uintptr_t pc)
{
    enter_loader();
    int found=0;
    for (unsigned i=0;i<ordered;i++)
        if (pc-(uintptr_t)order[i]->base < order[i]->pe.size) { found=1; break; }
    pthread_mutex_unlock(&module_lock);
    return found;
}

static int system_library(const char *name)
{
    static const char *const reserved[]={"ntdll.dll","kernelbase.dll","advapi32.dll","shell32.dll",
        "ole32.dll","oleaut32.dll","gdi32.dll","ws2_32.dll","comdlg32.dll","comctl32.dll",
        "version.dll","shlwapi.dll","imm32.dll","winspool.drv","msvcrt.dll","opengl32.dll",
        "dxgi.dll","d3d11.dll","vulkan-1.dll","secur32.dll","crypt32.dll","wininet.dll"};
    for (unsigned i=0;i<sizeof reserved/sizeof *reserved;i++)
        if (!strcasecmp(name,reserved[i])) return 1;
    return !strncasecmp(name,"api-ms-",7) || !strncasecmp(name,"ext-ms-",7);
}

static uint32_t bind_import(const char *,const char *);
static image32 *library(const char *input,int load)
{
    if (!input || !*input) return NULL;
    const char *s=input;
    for (const char *p=input;*p;p++) if (*p=='/' || *p=='\\') s=p+1;
    if (!*s || strlen(s)>250 || strchr(s,':') || !strcmp(s,".") || !strcmp(s,"..")) return NULL;
    char name[260];
    snprintf(name,sizeof name,"%s%s",s,strchr(s,'.') ? "" : ".dll");
    for (unsigned i=0;i<used;i++)
        if (!strcasecmp(images[i].name,name)) return images[i].failed ? NULL : images+i;
    if (!load || system_library(name) || used>=MAX_DLL) return NULL;

    // Search only the launch directory. No path supplied by an import
    // can select a parent directory, symlink or host library.
    // The working directory can change during startup or inside DllMain.
    // Use the same launch root for subsequent loads and their dependencies.
    const char *root=kd_game_dir();
    if (!root || !*root) return NULL;
    DIR *dir=opendir(root);
    if (!dir) return NULL;
    FILE *f=NULL;
    for (struct dirent *e;(e=readdir(dir));) if (!strcasecmp(e->d_name,name)) {
        strcpy(name,e->d_name);
#ifdef _WIN32
        char path[PATH_MAX];
        int n=snprintf(path,sizeof path,"%s/%s",root,name);
        if (n>0 && (size_t)n<sizeof path) f=fopen(path,"rb");
#else
        int fd=openat(dirfd(dir),name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
        struct stat st;
        if (fd>=0 && !fstat(fd,&st) && S_ISREG(st.st_mode)) f=fdopen(fd,"rb");
        if (fd>=0 && !f) close(fd);
#endif
        break;
    }
    closedir(dir);
    if (!f) return NULL;
    long len=fseek(f,0,SEEK_END) ? -1 : ftell(f);
    if (len<=0 || len>(512<<20) || fseek(f,0,SEEK_SET)) { fclose(f); return NULL; }
    uint8_t *file=malloc(len);
    int ok=file && fread(file,1,len,f)==(size_t)len;
    fclose(f);
    pe32_info pe;
    if (!ok || pe32_read(file,len,&pe)!=1 || !pe.dll) { free(file); return NULL; }
    image32 *m=images+used++;
    m->pe=pe;
    strcpy(m->name,name);
    snprintf(m->path,sizeof m->path,"C:\\Game\\%s",name);
    m->base=guest32_low(pe.preferred,pe.size);
    ok=m->base && pe32_map(file,len,m->base,pe.size,bind_import);
    free(file);
    if (!ok || !finish_image(m)) {
        m->failed=1;
        fprintf(stderr,"[i386] failed mapping %.100s\n",name);
        return NULL;
    }
    fprintf(stderr,"[i386] mapped %.100s\n",name);
    return m;
}

static uint32_t resolve_export(image32 *m,const char *name,unsigned depth)
{
    if (!m || !m->base || depth>16) return 0;
    const char *forward;
    uint32_t addr=pe32_export(m->base,&m->pe,name,&forward);
    if (!forward) return addr;
    const char *dot=strrchr(forward,'.');
    if (!dot || dot==forward || dot-forward>250 || !dot[1]) return 0;
    char dll[260];
    memcpy(dll,forward,dot-forward);
    dll[dot-forward]=0;
    int i=find_library(dll);
    if (i>=0) {
        guest32_imported(libraries[i]);
        return guest32_lookup(libraries[i],dot+1);
    }
    image32 *next=library(dll,1);
    if (next) next->pinned=1;
    return resolve_export(next,dot+1,depth+1);
}

static uint32_t bind_import(const char *dll,const char *name)
{
    int i=find_library(dll);
    uint32_t result;
    if (i>=0) {
        guest32_imported(libraries[i]);
        result=guest32_lookup(libraries[i],name);
    } else {
        image32 *m=library(dll,1);
        if (m) m->pinned=1;
        result=resolve_export(m,name,0);
    }
    return result ? result : guest32_missing(dll,name);
}

int guest32_map_main(const char *path,const uint8_t *file,size_t len,uint8_t *base,const pe32_info *pe)
{
    if (used || pe->dll || !pe->entry || strlen(path)>255) return 0;
    image32 *m=images+used++;
    m->pe=*pe; m->base=base; m->pinned=1;
    strcpy(m->name,path);
    snprintf(m->path,sizeof m->path,"C:\\Game\\%s",path);
    return pe32_map(file,len,base,pe->size,bind_import) && finish_image(m);
}
