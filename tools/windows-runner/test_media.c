// Verify guest lifetime independently of any decoder or Windows installation.
#include <assert.h>
#include "src/media_foundation.c"

static void *exercise(void *arg)
{
    (void)arg;
    for (int i = 0; i < 10000; ++i) {
        assert(mf_startup(0x20070, i & 1) == 0);
        assert(mf_shutdown() == 0);
    }
    return NULL;
}

int main(void)
{
    assert(!mf_shutdown() && !platform_refs);
    assert(mf_startup(0x30070, 0) == 0xc00d36e3u && !platform_refs);
    assert(!mf_startup(0x10070, 1) && platform_refs == 1);
    assert(!mf_startup(0x2ffff, 0) && platform_refs == 2);
    assert(mf_startup(UINT32_MAX, 1) == 0xc00d36e3u && platform_refs == 2);
    assert(!mf_shutdown() && platform_refs == 1);

    pthread_t workers[8];
    for (int i = 0; i < 8; ++i)
        assert(!pthread_create(&workers[i], NULL, exercise, NULL));
    for (int i = 0; i < 8; ++i) {
        void *result;
        assert(!pthread_join(workers[i], &result));
    }
    assert(platform_refs == 1);
    assert(!mf_shutdown() && !platform_refs);
    assert(!mf_startup(0x20070, 0) && platform_refs == 1);
    assert(!mf_shutdown() && !platform_refs);
    platform_refs = UINT32_MAX;
    assert(mf_startup(0x20070, 0) == 0x8007000eu && platform_refs == UINT32_MAX);
    return 0;
}
