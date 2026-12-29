// Host regression test using synthetic files only.
#include "widescreen.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

char *fps_patch_resolution_sjson(const char *source, size_t length, size_t *out_length)
{
    (void)source; (void)length; (void)out_length;
    abort(); // These fixtures never reach the resolution menu.
}

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    assert(f && fputs(text, f) >= 0 && !fclose(f));
}

static void expect(const char *path, const char *text)
{
    char buf[128] = {0};
    FILE *f = fopen(path, "r");
    assert(f && fread(buf, 1, sizeof buf, f) == strlen(text) && !fclose(f));
    assert(!strcmp(buf, text));
}

#define BACKUP ".porthub-widescreen/orig/"
#define FX "Content/Game/Animations/Fx.sjson"
#define LUA "Content/Scripts/UIData.lua"

int main(void)
{
    char root[] = "/tmp/porthub-wide-XXXXXX";
    assert(mkdtemp(root) && !chdir(root));
    const char *dirs[] = {
        "Content", "Content/Game", "Content/Game/Animations", "Content/Scripts",
        ".porthub-widescreen", BACKUP, BACKUP "Content", BACKUP "Content/Game",
        BACKUP "Content/Game/Animations", BACKUP "Content/Scripts",
    };
    size_t n = sizeof dirs / sizeof dirs[0];
    for (size_t i = 0; i < n; ++i) assert(!mkdir(dirs[i], 0700));

    put(BACKUP FX, "original");
    put(BACKUP LUA, "old script");
    put(FX, "// porthub-widescreen 2400x1080\npatched");
    put(LUA, "new script");
    assert(!widescreen_prepare(root, 1920, 1080));
    expect(FX, "original");
    expect(LUA, "new script");

    put(FX, "game update");
    put(LUA, "patched\n-- porthub-widescreen 2400x1080");
    widescreen_restore_files(root);
    expect(FX, "game update");
    expect(LUA, "old script");
    assert(!widescreen_active());

    // Never promote already-patched data to a pristine backup.
    assert(!unlink(BACKUP FX));
    put(FX, "// porthub-widescreen 2400x1080");
    assert(!widescreen_prepare(root, 2400, 1080));
    assert(access(BACKUP FX, F_OK) != 0);

    assert(!unlink(FX) && !unlink(LUA) && !unlink(BACKUP LUA));
    while (n) assert(!rmdir(dirs[--n]));
    assert(!chdir("/") && !rmdir(root));
    puts("Hades widescreen restore tests passed");
}
