// Host tests for the Windows startup path. No Android headers or game files.
#include "src/startup.h"
#include "src/relocate.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

// ASCII fixtures only. The Android runner uses the shared UTF-16 converter.
uint16_t *u2w_dup(const char *s)
{
    uint16_t *w = calloc(strlen(s) + 1, sizeof *w);
    for (size_t i = 0; s[i]; ++i) w[i] = (unsigned char)s[i];
    return w;
}

static void test_command(void)
{
    assert(kd_startup("App.exe", NULL) == 0);
    assert(strcmp(kd_command_line(), "C:\\Game\\App.exe") == 0);
    assert(!*kd_winmain_args());
    assert(*kd_argc() == 1 && !(*kd_argv())[1]);
    assert(kd_startup("", NULL) < 0);
    assert(kd_startup("App.exe", "line\nbreak") < 0);
    assert(kd_startup("App\".exe", "") < 0);

    const char *args = "Project -name=\"two words\" \"\" C:\\folder\\ \"end\\\\\" a\\\"b";
    assert(kd_startup("Project/bin/My Game.exe", args) == 0);
    const char *expected[] = {
        "C:\\Game\\Project\\bin\\My Game.exe", "Project", "-name=two words",
        "", "C:\\folder\\", "end\\", "a\"b"
    };
    assert(strcmp(kd_module_path(), expected[0]) == 0);
    assert(strcmp(kd_winmain_args(), args) == 0);
    char full[256];
    snprintf(full, sizeof full, "\"%s\" %s", expected[0], args);
    assert(strcmp(kd_command_line(), full) == 0);
    for (size_t i = 0; i <= strlen(full); i++) assert(kd_command_line_w()[i] == full[i]);
    assert(kd_configure_argv(0) == 0 && !*kd_argc() && !*kd_argv());
    assert(kd_configure_argv(1) == 0);
    assert(kd_configure_argv(2) != 0);
    assert(*kd_argc() == (int)(sizeof expected / sizeof *expected));
    for (int i = 0; i < *kd_argc(); ++i) assert(!strcmp((*kd_argv())[i], expected[i]));
    assert(!(*kd_argv())[*kd_argc()]);
    (*kd_argv())[1][0] = 'x';
    assert(strcmp(kd_winmain_args(), args) == 0);
}

static void test_crt(void)
{
    // Simulate the write performed by the first MSVC pre-C initializer.
    kd_set_app_type(2);
    assert(kd_get_app_type() == 2);
    assert(kd_set_fmode(0x8000) == 0);
    *kd_commode() = 0x4000;
    assert(*kd_commode() == 0x4000 && *kd_fmode() == 0x8000);
    assert(kd_set_fmode(123) == EINVAL && *kd_fmode() == 0x8000);
    assert(kd_set_new_mode(1) == 0 && kd_query_new_mode() == 1);
    assert(kd_set_new_mode(2) == -1 && kd_set_new_mode(0) == 1);
    assert(kd_configthreadlocale(1) == 2);
    assert(kd_configthreadlocale(0) == 1);
    assert(kd_configthreadlocale(2) == 1);
}

static void test_relocation(void)
{
    // Two images prefer the same address. Each has a TLS directory at 0x40
    // and a callback pointer in a separate block. One padding entry.
    uint8_t first[256] = {0}, second[256];
    uint16_t blocks[] = {0, 0, 16, 0, 0xa040, 0xa048, 0xa050, 0xa058,
                         0, 0, 12, 0, 0xa080, 0};
    memcpy(first + 16, blocks, sizeof blocks);
    const size_t fields[] = {64, 72, 80, 88, 128};
    const size_t targets[] = {96, 104, 112, 128, 192};
    for (int i = 0; i < 5; ++i) {
        uint64_t ptr = (uintptr_t)(first + targets[i]);
        memcpy(first + fields[i], &ptr, 8);
    }
    memcpy(second, first, sizeof first);
    assert(pe_relocate(first, sizeof first, (uintptr_t)first, 16, sizeof blocks) == 0);
    assert(pe_relocate(second, sizeof second, (uintptr_t)first, 16, sizeof blocks) == 5);
    for (int i = 0; i < 5; ++i) {
        uint64_t ptr;
        memcpy(&ptr, second + fields[i], 8);
        assert(ptr == (uintptr_t)(second + targets[i]));
    }
    assert(pe_relocate(second, sizeof second, 0, 16, 12) < 0);
    assert(pe_relocate(second, sizeof second, 0, 250, 12) < 0);
    second[20] = 0; // zero-sized block must not loop
    assert(pe_relocate(second, sizeof second, 0, 16, sizeof blocks) < 0);
    second[20] = 16;
    second[24] = 255; // DIR64 target would extend past the image
    assert(pe_relocate(second, sizeof second, 0, 16, sizeof blocks) < 0);
}

int main(void)
{
    test_command();
    test_crt();
    test_relocation();
    puts("Windows startup tests passed");
    return 0;
}
