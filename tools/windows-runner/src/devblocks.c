// Developer aid: native addresses in jit.txt (from simpleperf) -> the game's own x64 addresses in x64.txt.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
typedef struct dynablock_s dynablock_t;
dynablock_t *FindDynablockFromNativeAddress(void *addr);
uintptr_t getX64Address(dynablock_t *db, uintptr_t arm_addr);
static void *watch(void *a)
{
    (void)a;
    for (;; sleep(1)) {
        FILE *in = fopen("jit.txt", "r");
        if (!in) continue;
        FILE *out = fopen("x64.txt.part", "w");
        unsigned long long n;
        while (out && fscanf(in, "%llx", &n) == 1) {
            dynablock_t *db = FindDynablockFromNativeAddress((void *)(uintptr_t)n);
            fprintf(out, "%llx %llx\n", n, db ? (unsigned long long)getX64Address(db, n) : 0ull);
        }
        fclose(in);
        if (out) fclose(out);
        unlink("jit.txt");
        rename("x64.txt.part", "x64.txt");
    }
    return NULL;
}
void dev_blocks(void)
{
    pthread_t t;
    if (getenv("WINDOWS_DEV") && !pthread_create(&t, NULL, watch, NULL)) pthread_detach(t);
}
