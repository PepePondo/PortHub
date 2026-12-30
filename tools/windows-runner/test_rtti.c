// Synthetic MS x64 descriptors. The Android fixture also exercises real
// compiler-generated metadata in a rebased guest DLL.
#include "src/msvc_rtti.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char image[256];
uintptr_t seh_image_base(uintptr_t pc)
{
    return pc - (uintptr_t)image < sizeof image ? (uintptr_t)image : 0;
}

static kd_type_data *descriptor(const char *raw)
{
    kd_type_data *data = calloc(1, sizeof *data + strlen(raw) + 1);
    assert(data);
    strcpy(data->raw, raw);
    return data;
}

static int roots[2];
static void *lookup(void *data)
{
    return (void *)kd_type_name(data, &roots[0]);
}

static void test_names(void)
{
    kd_type_data *a = descriptor(".?AUItem@sample@@");
    kd_type_data *b = descriptor(a->raw);
    pthread_t threads[8];
    for (unsigned i = 0; i < 8; ++i) assert(!pthread_create(&threads[i], NULL, lookup, a));
    for (unsigned i = 0; i < 8; ++i) {
        void *name;
        assert(!pthread_join(threads[i], &name));
        assert(name == a->display && !strcmp(name, "struct sample::Item"));
    }
    assert(kd_type_hash(a) == UINT64_C(0xaeaf8aecd444c2d3));
    assert(kd_type_hash(a) == kd_type_hash(b));
    const char *other = kd_type_name(b, &roots[1]);
    assert(!strcmp(other, a->display));
    kd_type_destroy_list(&roots[0]);
    assert(!a->display && b->display == other);
    assert(!strcmp(kd_type_name(a, &roots[0]), other));
    kd_type_destroy_list(&roots[0]);
    kd_type_destroy_list(&roots[1]);
    assert(!a->display && !b->display);
    free(a);
    free(b);
}

static void check(const char *raw, const char *expected)
{
    kd_type_data *data = descriptor(raw);
    assert(!strcmp(kd_type_name(data, roots), expected));
    assert(!strcmp(data->raw, raw));
    kd_type_destroy_list(roots);
    free(data);
}

static void test_locator(void)
{
    uintptr_t base = (uintptr_t)image;
    uintptr_t vftable = base + 64, locator = base + 96;
    memcpy(image + 64 - sizeof locator, &locator, sizeof locator);
    uint32_t col[] = {1, 8, 0, 160, 192, 96};
    memcpy(image + 96, col, sizeof col);
    assert(kd_typeid(&vftable) == image + 160);
    col[5] = 32;
    memcpy(image + 96, col, sizeof col);
    assert(!kd_typeid(&vftable));
    col[5] = 96;
    col[3] = 248;
    memcpy(image + 96, col, sizeof col);
    assert(!kd_typeid(&vftable));
    locator = base + 240;
    memcpy(image + 64 - sizeof locator, &locator, sizeof locator);
    assert(!kd_typeid(&vftable));
    vftable = 0;
    assert(!kd_typeid(&vftable));
}

int main(void)
{
    test_names();
    test_locator();
    check("._N", "bool");
    check(".?AW4Kind@sample@@", "enum sample::Kind");
    check(".PEBUItem@sample@@", "struct sample::Item const * __ptr64");
    check(".?AU?$Pair@UItem@sample@@U12@@sample@@", "struct sample::Pair<struct sample::Item,struct sample::Item>");
    check(".?AU?$Size@$0BE@@sample@@", "struct sample::Size<20>");
    check(".?AVMissing@", ".?AVMissing@");
    check(".?AU9@", ".?AU9@");
    check(".P6AXXZ", ".P6AXXZ");
    char deep[512] = ".";
    for (int i = 0; i < 100; ++i) strcat(deep, "PEA");
    check(strcat(deep, "H"), deep);
    puts("MSVC RTTI tests passed");
    return 0;
}
