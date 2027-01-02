// Volatile guest registry. Never map key names to Android paths or
// manufacture installed products. Only the current user hive is writable.
#include <stdint.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct key32 {
    struct key32 *parent;
    char *name;
} key32;
typedef struct {
    key32 *key;
    char *name;
    unsigned type,size;
    void *bytes;
} value32;
static key32 keys[512];
static unsigned used=7; // predefined roots
static value32 values[512];
static struct { key32 *key; unsigned rights,id; } handles[128];
static unsigned serial,total;
static pthread_mutex_t registry_lock=PTHREAD_MUTEX_INITIALIZER;

static uint32_t registry(const char *op,const uint32_t *a)
{
    unsigned root=a[0]-0x80000000u,rights=~0u;
    key32 *key=NULL;
    if (root<7) key=&keys[root];
    else for (unsigned i=0;i<128;i++) {
        if (!handles[i].key || handles[i].id!=a[0]) continue;
        key=handles[i].key;
        rights=handles[i].rights;
        if (!strcmp(op,"RegCloseKey")) handles[i].key=NULL;
        break;
    }
    if (!key) return 6;
    if (!strcmp(op,"RegCloseKey")) return 0;
    const char *name=a[1] ? (char *)(uintptr_t)a[1] : "";
    if (strnlen(name,1025)>1024) return 87;
    int create=!strcmp(op,"RegCreateKeyExA");
    if (create || !strcmp(op,"RegOpenKeyExA")) {
        unsigned access=a[create ? 5 : 3],slot=0,disposition=2;
        uint32_t *out=(void *)(uintptr_t)a[create ? 7 : 4];
        if (!out || a[2]) return 87;
        *out=0;
        if (create && !(rights&4)) return 5;
        while (slot<128 && handles[slot].key) slot++;
        if (slot==128) return 4;
        char path[1025],*ctx=NULL;
        strcpy(path,name);
        for (char *s=strtok_r(path,"\\",&ctx);s;s=strtok_r(NULL,"\\",&ctx)) {
            unsigned i=7;
            while (i<used && (keys[i].parent!=key || strcasecmp(keys[i].name,s))) i++;
            if (i==used) {
                if (!create) return 2;
                if (key<keys+7 && key!=keys+1) return 5;
                if (used==512 || !(keys[i].name=strdup(s))) return 8;
                keys[i].parent=key;
                used++;
                disposition=1;
            }
            key=&keys[i];
        }
        if (key<keys+7 && key!=keys+1 && (access&6)) return 5;
        handles[slot].key=key;
        handles[slot].rights=access;
        *out=handles[slot].id=0xb1000000u|(++serial&0xffffff);
        if (create && a[8]) *(uint32_t *)(uintptr_t)a[8]=disposition;
        return 0;
    }
    if (a[2]) return 87;
    unsigned i=0;
    while (i<512 && values[i].key &&
           (values[i].key!=key || strcasecmp(values[i].name,name))) i++;
    value32 *v=values+i;
    void *data=(void *)(uintptr_t)a[4];
    if (!strcmp(op,"RegSetValueExA")) {
        unsigned n=a[5];
        if (!(rights&2) || (key<keys+7 && key!=keys+1)) return 5;
        if (n && !data) return 87;
        if (i==512 || n>4194304-total+v->size) return 8;
        void *copy=malloc(n ? n : 1);
        if (!copy) return 8;
        if (!v->key && !(v->name=strdup(name))) { free(copy); return 8; }
        if (n) memcpy(copy,data,n);
        free(v->bytes);
        total=total-v->size+n;
        v->bytes=copy;
        v->size=n;
        v->type=a[3];
        v->key=key;
        return 0;
    }
    if (!(rights&1)) return 5;
    if (i==512 || !v->key) return 2;
    if (a[3]) *(uint32_t *)(uintptr_t)a[3]=v->type;
    uint32_t *size=(void *)(uintptr_t)a[5];
    if (!size) return data ? 87 : 0;
    unsigned cap=data ? *size : 0;
    *size=v->size;
    if (data && cap<v->size) return 234;
    if (data) memcpy(data,v->bytes,v->size);
    return 0;
}

uint32_t guest32_registry(const char *op,const uint32_t *a)
{
    if (!strcmp(op,"RegOpenKeyA"))
        return guest32_registry("RegOpenKeyExA",(uint32_t[]){a[0],a[1],0,0x20019,a[2]});
    pthread_mutex_lock(&registry_lock);
    unsigned result=registry(op,a);
    pthread_mutex_unlock(&registry_lock);
    return result;
}
