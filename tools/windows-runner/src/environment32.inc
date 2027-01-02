// The guest owns its environment. Never consult or modify the Android
// environment. Store UTF-8 internally and copy snapshots to guest memory.
#include <pthread.h>
#include <stdlib.h>
#include <strings.h>
extern void *guest32_low(uint32_t,size_t);
extern void guest32_unmap(void *,size_t);

typedef struct variable32 {
    struct variable32 *next;
    char *key,*value;
} variable32;

typedef struct snapshot32 {
    struct snapshot32 *next;
    void *data;
    size_t bytes;
    int wide;
} snapshot32;

static variable32 *variables;
static snapshot32 *snapshots;
static pthread_mutex_t env_lock=PTHREAD_MUTEX_INITIALIZER;

static char *env_text(uint32_t address,int wide)
{
    if (!address) return NULL;
    if (!wide) return strdup((const char *)(uintptr_t)address);
    const uint16_t *src=(const void *)(uintptr_t)address;
    size_t len=0;
    while (src[len]) ++len;
    size_t n=encode_units(src,len+1,NULL,0,1,0,0,NULL);
    char *s=n ? malloc(n) : NULL;
    if (s && encode_units(src,len+1,(uint8_t *)s,n,1,0,0,NULL)!=n) {
        free(s);
        return NULL;
    }
    return s;
}

static int env_set(const char *key,const char *value)
{
    variable32 **link=&variables;
    while (*link && strcasecmp((*link)->key,key)<0) link=&(*link)->next;
    variable32 *v=*link;
    int found=v && !strcasecmp(v->key,key);
    if (!value) {
        if (found) {
            *link=v->next;
            free(v->key);
            free(v->value);
            free(v);
        }
        return 1;
    }
    char *copy=strdup(value);
    if (!copy) return text_error(8);
    if (!found) {
        v=calloc(1,sizeof *v);
        if (!v || !(v->key=strdup(key))) { free(copy); free(v); return text_error(8); }
        v->next=*link;
        *link=v;
    }
    free(v->value);
    v->value=copy;
    return 1;
}

static uint32_t env_snapshot(int wide)
{
    size_t bytes=variables ? 1 : 2;
    for (variable32 *v=variables;v;v=v->next) {
        bytes+=strlen(v->key)+strlen(v->value)+2;
        if (bytes>INT32_MAX/2) return text_error(8);
    }
    char *block=calloc(1,bytes);
    if (!block) return text_error(8);
    char *p=block;
    for (variable32 *v=variables;v;v=v->next) {
        size_t k=strlen(v->key),n=strlen(v->value)+1;
        memcpy(p,v->key,k);
        p[k]='=';
        memcpy(p+k+1,v->value,n);
        p+=k+1+n;
    }
    snapshot32 *s=calloc(1,sizeof *s);
    size_t size=wide ? 2*bytes : bytes;
    if (!s || !(s->data=guest32_low(0x64000000,size))) {
        free(block); free(s);
        return text_error(8);
    }
    if (wide) decode_bytes((const uint8_t *)block,bytes,s->data,bytes,1,0);
    else memcpy(s->data,block,bytes);
    free(block);
    s->wide=wide;
    s->bytes=size;
    s->next=snapshots;
    snapshots=s;
    return (uintptr_t)s->data;
}

static uint32_t expand32(const uint32_t *a)
{
    if (!a[0]) return text_error(87);
    size_t length=0;
    for (int pass=0;pass<2;pass++) {
        const char *p=(void *)(uintptr_t)a[0];
        char *out=pass ? (void *)(uintptr_t)a[1] : NULL;
        length=0;
        while (*p) {
            const char *q=strchr(p+1,'%'),*s=p;
            size_t n=1;
            if (*p=='%' && q) {
                n=q-p+1;
                for (variable32 *v=variables;v;v=v->next) {
                    if (strlen(v->key)==n-2 && !strncasecmp(v->key,p+1,n-2)) {
                        s=v->value;
                        break;
                    }
                }
                if (s!=p) n=strlen(s);
                p=q+1;
            } else if (*p!='%') {
                n=q ? (size_t)(q-p) : strlen(p);
                p+=n;
            } else p++;
            if (n>=UINT32_MAX-length) return text_error(8);
            if (out) memcpy(out+length,s,n);
            length+=n;
        }
        if (!a[1] || a[2]<=length) break;
        if (out) out[length]=0;
    }
    return length+1;
}

static uint32_t env_request(const char *name,const uint32_t *a)
{
    int wide=name[strlen(name)-1]=='W';
    if (!strcmp(name,"ExpandEnvironmentStringsA")) return expand32(a);
    if (!strncmp(name,"GetEnvironmentStrings",21)) return env_snapshot(wide);
    if (!strncmp(name,"FreeEnvironmentStrings",22)) {
        snapshot32 **link=&snapshots;
        while (*link && (uintptr_t)(*link)->data!=a[0]) link=&(*link)->next;
        snapshot32 *s=*link;
        if (!s || s->wide!=wide) return text_error(87);
        *link=s->next;
        guest32_unmap(s->data,s->bytes);
        free(s);
        return 1;
    }
    char *key=env_text(a[0],wide);
    if (!key || !*key || strchr(key,'=')) { free(key); return text_error(87); }
    if (name[0]=='S') {
        char *value=env_text(a[1],wide);
        uint32_t result=a[1] && !value ? text_error(8) : env_set(key,value);
        free(value);
        free(key);
        return result;
    }
    variable32 *v=variables;
    while (v && strcasecmp(v->key,key)) v=v->next;
    free(key);
    if (!v) return text_error(203);
    size_t bytes=strlen(v->value)+1;
    uint32_t need=wide ? decode_bytes((const uint8_t *)v->value,bytes,NULL,0,1,0) : bytes;
    if (a[2]<need) return need;
    void *out=(void *)(uintptr_t)a[1];
    if (!out) return text_error(87);
    if (wide) decode_bytes((const uint8_t *)v->value,bytes,out,need,1,0);
    else memcpy(out,v->value,bytes);
    if (need==1) set_last_error(0);
    return need-1;
}

uint32_t guest32_environment(const char *name,const uint32_t *a)
{
    static int initialized;
    pthread_mutex_lock(&env_lock);
    if (!initialized) {
        initialized=env_set("OS","Windows_NT") && env_set("PROCESSOR_ARCHITECTURE","x86") &&
            env_set("SystemDrive","C:");
    }
    uint32_t result=initialized ? env_request(name,a) : 0;
    pthread_mutex_unlock(&env_lock);
    return result;
}
