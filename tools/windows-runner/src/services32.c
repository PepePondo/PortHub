// Windows i386 CRITICAL_SECTION is 24 bytes. Never pass it to a Win64 shim.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "shim.h"
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <stdatomic.h>
#include <sys/resource.h>
#include <sched.h>
#include <errno.h>

typedef struct { u32 debug; int32_t locks; u32 depth,owner,semaphore,spin; } critical32;
_Static_assert(sizeof(critical32)==24,"x86 critical section");
static pthread_mutex_t cs_guard=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake=PTHREAD_COND_INITIALIZER;

static u32 section(const char *name,const u32 *a)
{
    critical32 *cs=(void *)(uintptr_t)a[0];
    u32 tid=cur_teb()->tid;
    int attempt=!strcmp(name,"TryEnterCriticalSection");
    if (!cs) return 0;
    pthread_mutex_lock(&cs_guard);
    if (!strncmp(name,"Initialize",10) || name[0]=='D') {
        *cs=(critical32){.locks=-1,.spin=strstr(name,"SpinCount") ? a[1] : 0};
    } else if (name[0]=='L') {
        if (cs->owner!=tid || !cs->depth) {
            pthread_mutex_unlock(&cs_guard);
            set_last_error(288);
            return 0;
        }
        --cs->locks;
        if (!--cs->depth) {
            cs->owner=0;
            pthread_cond_broadcast(&wake);
        }
    } else {
        if (attempt && cs->owner && cs->owner!=tid) {
            pthread_mutex_unlock(&cs_guard);
            return 0;
        }
        ++cs->locks;
        while (cs->owner && cs->owner!=tid) pthread_cond_wait(&wake,&cs_guard);
        cs->owner=tid;
        ++cs->depth;
    }
    pthread_mutex_unlock(&cs_guard);
    return 1;
}

static _Thread_local unsigned depth,model;
static _Atomic unsigned periods[1001];
u32 guest32_services(const char *name,const u32 *a)
{
    if (!strcmp(name,"TerminateProcess")) {
        // Only the guest process pseudo-handle is valid here. A forced
        // exit must not dispatch DLL detach or guest cleanup callbacks.
        if (a[0]!=UINT32_MAX) { set_last_error(6); return 0; }
        _exit((int)a[1]);
    }
    if (strstr(name,"CriticalSection")) return section(name,a);
    if (!strcmp(name,"GetProcessAffinityMask")) {
        if (a[0]!=UINT32_MAX) { set_last_error(6); return 0; }
        if (!a[1] || !a[2]) { set_last_error(87); return 0; }
        cpu_set_t allowed;
        if (sched_getaffinity(getpid(),sizeof allowed,&allowed)) { set_last_error(5); return 0; }
        u32 mask=0;
        for (unsigned i=0;i<32;i++) if (CPU_ISSET(i,&allowed)) mask|=1u<<i;
        long n=sysconf(_SC_NPROCESSORS_ONLN);
        *(u32 *)(uintptr_t)a[1]=mask;
        *(u32 *)(uintptr_t)a[2]=n>=32 || n<1 ? UINT32_MAX : mask|((1u<<n)-1);
        return 1;
    }
    if (!strcmp(name,"SetThreadAffinityMask") || !strcmp(name,"SetThreadPriority")) {
        hobj_t *h=h_get(a[0]==0xfffffffeu ? (u64)-2 : a[0]);
        if (!h || h->type!=H_THREAD || !h->thr || !h->thr->tid || h->thr->done) {
            set_last_error(6);
            return 0;
        }
        if (!strcmp(name,"SetThreadAffinityMask")) {
            if (!a[1]) { set_last_error(87); return 0; }
            cpu_set_t old,next;
            CPU_ZERO(&next);
            pid_t tid=h->thr->tid;
            if (sched_getaffinity(tid,sizeof old,&old)) { set_last_error(5); return 0; }
            u32 prior=0;
            for (unsigned i=0;i<32;i++) {
                if (CPU_ISSET(i,&old)) prior|=1u<<i;
                if (a[1]&(1u<<i)) CPU_SET(i,&next);
            }
            if (!prior) { set_last_error(50); return 0; }
            if (sched_setaffinity(tid,sizeof next,&next)) {
                set_last_error(errno==EINVAL ? 87 : 5);
                return 0;
            }
            return prior;
        }
        int priority=(int32_t)a[1];
        if ((priority<-2 || priority>2) && priority!=-15 && priority!=15) {
            set_last_error(87);
            return 0;
        }
        int nice=priority==-15 ? 19 : priority==15 ? -16 : -2*priority;
        if (setpriority(PRIO_PROCESS,h->thr->tid,nice)) { set_last_error(5); return 0; }
        return 1;
    }
    if (!strcmp(name,"CoUninitialize")) {
        if (depth) --depth;
        return 0;
    }
    if (!strncmp(name,"CoInitialize",12)) {
        if (a[0]) return 0x80070057;
        unsigned mode=name[12] ? a[1]&2 : 2;
        if (depth && model!=mode) return 0x80010106;
        model=mode;
        return depth++ ? 1 : 0;
    }
    if (!strcmp(name,"timeGetTime")) {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC,&t);
        return t.tv_sec*1000ull+t.tv_nsec/1000000;
    }
    unsigned ms=a[0];
    if (!ms || ms>1000) return 97;
    if (!strcmp(name,"timeBeginPeriod")) {
        // The runner already uses Android high resolution clocks.
        struct timespec resolution;
        if (clock_getres(CLOCK_MONOTONIC,&resolution) ||
            resolution.tv_sec || resolution.tv_nsec>ms*1000000u) return 97;
        periods[ms]++;
        return 0;
    }
    unsigned count=periods[ms];
    while (count && !atomic_compare_exchange_weak(&periods[ms],&count,count-1)) {}
    return count ? 0 : 97;
}
