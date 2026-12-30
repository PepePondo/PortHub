// Startup state for one Windows process. Built before Box64 starts any guest
// threads. None of the guest's arguments are interpreted by an Android shell.
#include "startup.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint16_t *u2w_dup(const char *s);

static char module[sizeof("C:\\Game\\") + 255];
static char *command, *tail, *word_storage;
static uint16_t *wide;
static int argc;
static char **argv, **words;
static int commode, fmode = 0x4000 /* _O_TEXT */, new_mode, app_type;
static _Thread_local int thread_locale = 2; // _DISABLE_PER_THREAD_LOCALE

// WinMain receives the unparsed tail. The CRT also exposes separate, writable
// argv strings. Backslashes are literal except in runs just before a quote.
static void split_args(const char *src, char *dst)
{
    argv = words;
    argc = 1;
    argv[0] = dst;
    strcpy(dst, module);
    dst += strlen(dst) + 1;
    while (*src) {
        src += strspn(src, " \t");
        if (!*src) break;
        argv[argc++] = dst;
        int quoted = 0;
        while (*src && (quoted || (*src != ' ' && *src != '\t'))) {
            size_t slashes = strspn(src, "\\");
            src += slashes;
            size_t copy = *src == '"' ? slashes / 2 : slashes;
            memset(dst, '\\', copy);
            dst += copy;
            if (*src == '"') {
                ++src;
                if (slashes % 2) *dst++ = '"';
                else if (quoted && *src == '"') *dst++ = *src++;
                else quoted = !quoted;
            } else if (*src && (quoted || (*src != ' ' && *src != '\t'))) {
                *dst++ = *src++;
            }
        }
        *dst++ = 0;
    }
    argv[argc] = NULL;
}

// Only called before guest code runs. The CRT exposes argv as writable, so
// keep the original allocation separately from the pointer it exposes.
static void clear_command(void)
{
    free(command);
    free(word_storage);
    free(words);
    free(wide);
    command = word_storage = tail = NULL;
    argv = words = NULL;
    wide = NULL;
    argc = 0;
}

int kd_startup(const char *exe, const char *args)
{
    if (!exe || !*exe || strpbrk(exe, "\"\r\n") || strlen(exe) > 255) return -1;
    if (!args) args = "";
    if (strpbrk(args, "\r\n")) return -1;
    args += strspn(args, " \t");
    snprintf(module, sizeof module, "C:\\Game\\%s", exe);
    for (char *p = module; *p; ++p) if (*p == '/') *p = '\\';

    int quote = strpbrk(module, " \t") != NULL;
    size_t prefix = strlen(module) + 2 * quote + (*args != 0);
    size_t len = strlen(args);
    if (len > 32767 - prefix - 1) return -1;
    clear_command();
    command = malloc(prefix + len + 1);
    word_storage = malloc(strlen(module) + 1 + len + 1);
    // Each word after the first needs at least one separating space.
    words = calloc(len / 2 + 3, sizeof *words);
    if (!command || !word_storage || !words) { clear_command(); return -1; }
    snprintf(command, prefix + len + 1, "%s%s%s%s%s", quote ? "\"" : "", module,
             quote ? "\"" : "", *args ? " " : "", args);
    tail = command + prefix;
    wide = u2w_dup(command);
    if (!wide) { clear_command(); return -1; }
    split_args(tail, word_storage);
    return 0;
}

const char *kd_module_path(void) { return module; }
char *kd_command_line(void) { return command; }
uint16_t *kd_command_line_w(void) { return wide; }

// Shell32 returns one LocalFree-compatible block, independent of CRT argv.
// Its first word is the executable name, even when leading whitespace makes
// that word empty. An empty command line instead requests the module path.
uint16_t **kd_command_argv(const uint16_t *line, int *count)
{
    if (!line || !count) return NULL;
    *count = 0;
    uint16_t *fallback = NULL;
    if (!*line) {
        fallback = u2w_dup(module);
        if (!fallback) return NULL;
        line = fallback;
    }
    size_t len = 0;
    while (len < 32768 && line[len]) ++len;
    if (len == 32768) { free(fallback); return NULL; }
    size_t slots = len / 2 + 4;
    uint16_t **out = malloc(slots * sizeof *out + (len + 2) * sizeof **out);
    if (!out) { free(fallback); return NULL; }
    uint16_t *dst = (uint16_t *)(out + slots);
    int n = 0;
    out[n++] = dst;
    if (fallback) {
        memcpy(dst, fallback, (len + 1) * sizeof *dst);
        free(fallback);
    } else {
        int quoted = *line == '"';
        if (quoted) ++line;
        while (*line && (quoted ? *line != '"' : (*line != ' ' && *line != '\t')))
            *dst++ = *line++;
        if (quoted && *line) ++line;
        *dst++ = 0;
        for (;;) {
            while (*line == ' ' || *line == '\t') ++line;
            if (!*line) break;
            out[n++] = dst;
            quoted = 0;
            while (*line && (quoted || (*line != ' ' && *line != '\t'))) {
                size_t slashes = 0;
                while (*line == '\\') { ++slashes; ++line; }
                size_t copy = *line == '"' ? slashes / 2 : slashes;
                for (size_t i = 0; i < copy; ++i) *dst++ = '\\';
                if (*line == '"') {
                    ++line;
                    if (slashes & 1) *dst++ = '"';
                    else {
                        // In a run of quotes, each group of three emits one
                        // literal quote. An open quote counts toward the run.
                        ++quoted;
                        while (*line == '"') {
                            ++line;
                            if (++quoted == 3) { *dst++ = '"'; quoted = 0; }
                        }
                        if (quoted == 2) quoted = 0;
                    }
                } else if (*line && (quoted || (*line != ' ' && *line != '\t'))) {
                    *dst++ = *line++;
                }
            }
            *dst++ = 0;
        }
    }
    out[n] = NULL;
    *count = n;
    return out;
}
char *kd_winmain_args(void) { return tail; }
int *kd_argc(void) { return &argc; }
char ***kd_argv(void) { return &argv; }
int kd_configure_argv(int mode)
{
    if (mode == 0) { argc = 0; argv = NULL; return 0; }
    if (mode == 1) { split_args(tail, word_storage); return 0; }
    return mode == 2 ? ENOTSUP : EINVAL; // wildcard expansion is unsupported
}

// The MSVC pre-C initializer writes through these addresses before WinMain.
int *kd_commode(void) { return &commode; }
int *kd_fmode(void) { return &fmode; }
int kd_set_fmode(int mode)
{
    if (mode != 0x4000 && mode != 0x8000 && mode != 0x10000) return errno = EINVAL;
    fmode = mode;
    return 0;
}
int kd_set_new_mode(int mode)
{
    if (mode != 0 && mode != 1) { errno = EINVAL; return -1; }
    int old = new_mode;
    new_mode = mode;
    return old;
}
int kd_query_new_mode(void) { return new_mode; }
void kd_set_app_type(int type) { app_type = type; }
int kd_get_app_type(void) { return app_type; }
int kd_configthreadlocale(int mode)
{
    int old = thread_locale;
    if (mode == 1 || mode == 2) thread_locale = mode;
    else if (mode) { errno = EINVAL; return -1; }
    return old;
}
