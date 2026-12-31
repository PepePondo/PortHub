// UCRT functions DXVK's Windows x64 DLLs import. Wildcard: Windows wide
// strings are UTF-16 (2 bytes per code unit), while bionic's wchar_t is 32-bit,
// so every wcs* entry here works on WCHAR16 arrays, never on native wcs*.
#include "shim.h"
#include "startup.h"
#include "wide.h"
#include "worker.h"
#include "msvc_runtime.h"
#include "msvc_rtti.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <math.h>
#include <locale.h>
#include <wctype.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/random.h>
#include <sys/stat.h>

typedef uint16_t wc16;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

static size_t w16len(const wc16 *s) { size_t n = 0; while (s && s[n]) ++n; return n; }
static int w16cmp(const wc16 *a, const wc16 *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return (int)*a - (int)*b;
}
static int w16ncmp(const wc16 *a, const wc16 *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i]) return (int)a[i] - (int)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}
static int w16icmp(const wc16 *a, const wc16 *b)
{
    while (*a && *b) {
        wc16 x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
        wc16 y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
        if (x != y) return (int)x - (int)y;
        ++a; ++b;
    }
    return (int)*a - (int)*b;
}
static size_t kd_wcslen(const wc16 *s) { return w16len(s); }
static size_t kd_wcsnlen(const wc16 *s, size_t n)
{
    size_t i = 0; while (i < n && s[i]) ++i; return i;
}
static int kd_wcscmp(const wc16 *a, const wc16 *b) { return w16cmp(a, b); }
static int kd_wcsncmp(const wc16 *a, const wc16 *b, size_t n) { return w16ncmp(a, b, n); }
static int kd_wcsnicmp(const wc16 *a, const wc16 *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        int x = towlower(a[i]), y = towlower(b[i]);
        if (x != y || !x) return x - y;
    }
    return 0;
}
static const wc16 *kd_wcschr(const wc16 *s, wc16 c)
{
    while (*s && *s != c) ++s;
    return *s == c ? s : NULL;
}
static const wc16 *kd_wcsrchr(const wc16 *s, wc16 c)
{
    const wc16 *match = NULL;
    do { if (*s == c) match = s; } while (*s++);
    return match;
}
static const wc16 *kd_wcsstr(const wc16 *s, const wc16 *needle)
{
    size_t n = w16len(needle);
    if (!n) return s;
    for (; *s; ++s)
        if (*s == *needle && !w16ncmp(s, needle, n)) return s;
    return NULL;
}
static int kd_iswalpha(wc16 c) { return iswalpha(c); }
static int kd_iswalnum(wc16 c) { return iswalnum(c); }
static int kd_iswupper(wc16 c) { return iswupper(c); }
static int kd_iswlower(wc16 c) { return iswlower(c); }
static int kd_iswxdigit(wc16 c) { return iswxdigit(c); }
static int kd_wcsicmp(const wc16 *a, const wc16 *b) { return w16icmp(a, b); }
static int kd_wcsicmp_u16(const wc16 *a, const wc16 *b) { return w16icmp(a, b); }
static int kd_wcscoll(const wc16 *a, const wc16 *b) { return w16cmp(a, b); }
static size_t kd_wcsxfrm(wc16 *dst, const wc16 *src, size_t n)
{
    size_t len = w16len(src);
    if (dst && n) { size_t c = len < n - 1 ? len : n - 1; memcpy(dst, src, c * 2); dst[c] = 0; }
    return len;
}
// The MSVC headers also expand the isw* predicates to iswctype with
// Windows classification bits, which differ from native wctype_t.
enum { UPPER = 1, LOWER = 2, DIGIT = 4, SPACE = 8, PUNCT = 16, CONTROL = 32,
       BLANK = 64, HEX = 128, LETTER = 256, ALPHA = LETTER | UPPER | LOWER };
static int kd_iswctype(wc16 c, wc16 type)
{
    return ((type & UPPER) && iswupper(c)) || ((type & LOWER) && iswlower(c)) ||
           ((type & DIGIT) && iswdigit(c)) || ((type & SPACE) && iswspace(c)) ||
           ((type & PUNCT) && iswpunct(c)) || ((type & CONTROL) && iswcntrl(c)) ||
           ((type & BLANK) && c != '\t' && iswblank(c)) ||
           ((type & HEX) && iswxdigit(c)) || ((type & LETTER) && iswalpha(c));
}
static u32 kd_wctype(const char *name)
{
    static const struct { const char *name; u32 mask; } types[] = {
        {"alpha", ALPHA}, {"alnum", ALPHA | DIGIT}, {"upper", UPPER}, {"lower", LOWER},
        {"digit", DIGIT}, {"xdigit", HEX}, {"cntrl", CONTROL}, {"punct", PUNCT},
        {"space", SPACE}, {"blank", BLANK}, {"graph", PUNCT | ALPHA | DIGIT},
        {"print", BLANK | PUNCT | ALPHA | DIGIT}
    };
    for (size_t i = 0; i < sizeof types / sizeof *types; ++i)
        if (!strcmp(name, types[i].name)) return types[i].mask;
    return 0;
}
static u32 kd_towlower(u32 c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static u32 kd_towupper(u32 c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

// UTF-8 <-> UTF-16 (BMP + surrogate pairs)
static int utf8_decode(const char *s, size_t n, u32 *out, size_t *used)
{
    if (!n || !s) { *used = 0; return 0; }
    const u8 *p = (const u8 *)s;
    if (p[0] < 0x80) { *out = p[0]; *used = 1; return 0; }
    if ((p[0] & 0xE0) == 0xC0 && n >= 2) { *out = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); *used = 2; return 1; }
    if ((p[0] & 0xF0) == 0xE0 && n >= 3) {
        *out = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); *used = 3; return 1;
    }
    if ((p[0] & 0xF8) == 0xF0 && n >= 4) {
        *out = ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
        *used = 4; return 2;
    }
    *out = 0xFFFD; *used = 1; return 1;
}
static size_t kd_mbrtowc(wc16 *pwc, const char *s, size_t n, void *state)
{
    (void)state;
    if (!s) return 0;
    u32 cp; size_t used;
    int units = utf8_decode(s, n, &cp, &used);
    if (!cp) { if (pwc) *pwc = 0; return 0; }
    if (units == 2 && cp > 0xFFFF) {
        if (pwc) { pwc[0] = (wc16)(0xD800 + ((cp - 0x10000) >> 10)); pwc[1] = (wc16)(0xDC00 + ((cp - 0x10000) & 0x3FF)); }
        used = 3; // keep the fourth byte for the low surrogate call
        // Simple callers (DXVK) only convert BMP paths; still keep progress.
        return used;
    }
    if (pwc) *pwc = (wc16)cp;
    return used;
}
static size_t kd_mbsrtowcs(wc16 *dst, const char **src, size_t len, void *state)
{
    (void)state;
    if (!src || !*src) return 0;
    const char *p = *src; size_t count = 0;
    while (len == 0 || count + 1 < len) {
        u32 cp; size_t used;
        utf8_decode(p, strlen(p), &cp, &used);
        if (!cp) {
            if (dst) dst[count] = 0;
            *src = NULL;
            return count;
        }
        if (dst) dst[count++] = (wc16)cp;
        else ++count;
        p += used;
    }
    if (dst) dst[count] = 0;
    *src = p;
    return count;
}
static size_t kd_wcrtomb(char *dst, wc16 wc, void *state)
{
    (void)state;
    if (!dst) return 1;
    if (wc < 0x80) { dst[0] = (char)wc; return 1; }
    if (wc < 0x800) { dst[0] = (char)(0xC0 | (wc >> 6)); dst[1] = (char)(0x80 | (wc & 0x3F)); return 2; }
    dst[0] = (char)(0xE0 | (wc >> 12)); dst[1] = (char)(0x80 | ((wc >> 6) & 0x3F)); dst[2] = (char)(0x80 | (wc & 0x3F));
    return 3;
}

static u64 kd_strtoul(const char *s, char **end, int base) { return (u32)strtoul(s, end, base); }
static u64 kd_strtoull(const char *s, char **end, int base) { return strtoull(s, end, base); }
static char *kd_getenv(const char *name) { return getenv(name); }
static char *kd_setlocale(int cat, const char *loc)
{
    (void)cat;
    if (!loc || !*loc || !strcmp(loc, "C") || !strcmp(loc, "POSIX")) return (char *)"C";
    return (char *)"C";
}
static void *kd_localeconv(void)
{
    static struct { char *a[10]; char b[16]; } lc = { {(char *)".", (char *)"", (char *)"", (char *)"", (char *)"", (char *)"", (char *)"", (char *)"", (char *)"", (char *)""}, {0} };
    return &lc;
}
static int kd_mb_cur_max(void) { return 1; }
static int kd_fstat64(int fd, void *out)
{
    struct stat st;
    if (fstat(fd, &st)) { errno = EBADF; return -1; }
    u8 *p = out; memset(p, 0, 48);
    *(u32 *)(p + 0) = (u32)st.st_dev;
    *(u16 *)(p + 4) = (u16)st.st_ino;
    *(u16 *)(p + 6) = (u16)st.st_mode;
    *(u16 *)(p + 8) = (u16)st.st_nlink;
    *(u16 *)(p + 10) = (u16)st.st_uid;
    *(u16 *)(p + 12) = (u16)st.st_gid;
    *(int64_t *)(p + 16) = (int64_t)st.st_size;
    *(int64_t *)(p + 24) = (int64_t)st.st_atime;
    *(int64_t *)(p + 32) = (int64_t)st.st_mtime;
    *(int64_t *)(p + 40) = (int64_t)st.st_ctime;
    return 0;
}
static int kd_lock_file(FILE *f) { (void)f; return 0; }
static int kd_unlock_file(FILE *f) { (void)f; return 0; }
// The bridge passes integer registers only: floating arguments and results go through XMM0 and XMM1.
#define BINARY_FP(fn) \
static u64 kd_##fn(void) \
{ \
    uint8_t *xmm = bx_emu_xmm(bx_current_emu()); \
    float a, b; \
    memcpy(&a, xmm, sizeof a); \
    memcpy(&b, xmm + 16, sizeof b); \
    a = fn(a, b); \
    memcpy(xmm, &a, sizeof a); \
    return 0; \
}
BINARY_FP(fmaxf)
BINARY_FP(fminf)
#undef BINARY_FP
static FILE *kd_fdopen(int fd, const char *mode) { return fdopen(fd, mode); }

static char *w2u_alloc(const wc16 *s)
{
    size_t n = w16len(s), cap = n * 4 + 1;
    char *out = malloc(cap); size_t k = 0;
    for (size_t i = 0; i < n; ++i) {
        u32 c = s[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        }
        if (c < 0x80) out[k++] = (char)c;
        else if (c < 0x800) { out[k++] = (char)(0xC0 | (c >> 6)); out[k++] = (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { out[k++] = (char)(0xE0 | (c >> 12)); out[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[k++] = (char)(0x80 | (c & 0x3F)); }
        else { out[k++] = (char)(0xF0 | (c >> 18)); out[k++] = (char)(0x80 | ((c >> 12) & 0x3F)); out[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[k++] = (char)(0x80 | (c & 0x3F)); }
    }
    out[k] = 0; return out;
}
static FILE *kd_wfopen(const wc16 *name, const wc16 *mode)
{
    char *n = w2u_alloc(name), *m = w2u_alloc(mode);
    FILE *f = fopen(n, m); free(n); free(m); return f;
}
static int kd_wfopen_s(FILE **out, const wc16 *name, const wc16 *mode)
{
    if (!out) return EINVAL;
    *out = kd_wfopen(name, mode);
    return *out ? 0 : (errno ? errno : EINVAL);
}

// ---- stdio wrappers ----
static FILE *kd_fopen(const char *n, const char *m) { return fopen(n, m); }
static int kd_fclose(FILE *f) { return fclose(f); }
static int kd_fflush(FILE *f) { return fflush(f); }
static size_t kd_fread(void *p, size_t s, size_t n, FILE *f) { return fread(p, s, n, f); }
static size_t kd_fwrite(const void *p, size_t s, size_t n, FILE *f) { return fwrite(p, s, n, f); }
static int kd_fseek(FILE *f, long off, int whence) { return fseek(f, off, whence); }
static int kd_fseeki64(FILE *f, int64_t off, int whence) { return fseeko(f, off, whence); }
static long kd_ftell(FILE *f) { return ftell(f); }
static int64_t kd_ftelli64(FILE *f) { return ftello(f); }
static int kd_fputc(int c, FILE *f) { return fputc(c, f); }
static int kd_putc(int c, FILE *f) { return putc(c, f); }
static int kd_fputs(const char *s, FILE *f) { return fputs(s, f); }
static int kd_getc(FILE *f) { return getc(f); }
static int kd_ungetc(int c, FILE *f) { return ungetc(c, f); }
static int kd_setvbuf(FILE *f, char *buf, int mode, size_t size) { return setvbuf(f, buf, mode, size); }
static int kd_fputwc(wc16 c, FILE *f) { char b[8]; size_t n = kd_wcrtomb(b, c, NULL); return fwrite(b, 1, n, f) == n ? c : -1; }
static int kd_putwc(wc16 c, FILE *f) { return kd_fputwc(c, f); }
static wc16 kd_getwc(FILE *f)
{
    int c = fgetc(f); if (c < 0) return (wc16)0xFFFF;
    if (c < 0x80) return (wc16)c;
    char b[4]; b[0] = (char)c; int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 3;
    for (int i = 0; i < extra; ++i) { int x = fgetc(f); if (x < 0) return (wc16)0xFFFF; b[i + 1] = (char)x; }
    u32 cp; size_t used; utf8_decode(b, (size_t)extra + 1, &cp, &used);
    return (wc16)cp;
}
static wc16 kd_ungetwc(wc16 c, FILE *f) { (void)c; (void)f; return (wc16)0xFFFF; }
static int kd_fd_fileno(FILE *f) { return fileno(f); }
static int kd_write_fd(int fd, const void *buf, unsigned n) { return (int)write(fd, buf, n); }
static int kd_read_fd(int fd, void *buf, unsigned n) { return (int)read(fd, buf, n); }
static int64_t kd_lseeki64(int fd, int64_t off, int whence) { return lseek(fd, off, whence); }
static intptr_t kd_get_osfhandle(int fd) { return (intptr_t)fd; }
static int kd_rmode(int fd, int mode) { (void)fd; (void)mode; return 0; }
static FILE *kd_iob_func(unsigned idx) { return idx == 0 ? stdout : idx == 1 ? stderr : stdin; }
static int kd_vfwprintf(u64 options, FILE *f, const wc16 *fmt, void *locale, const u64 *args)
{
    (void)options; (void)locale; (void)args;
    if (f && fmt) { char *s = w2u_alloc(fmt); fputs(s, f); free(s); }
    return 0;
}

static void kd_assert(const char *expr, const char *file, unsigned line)
{
    fprintf(stderr, "[ucrt] assertion failed: %s (%s:%u)\n", expr ? expr : "?", file ? file : "?", line);
    abort();
}
static u64 kd_exit_crt(u64 code) { _exit((int)code); }
static u64 kd_beginthreadex(u64 sa, u64 stack, u64 start, u64 arg, u64 flags, u64 tid)
{
    bx_import_t *p = shim_lookup("KERNEL32.dll", "CreateThread");
    if (!p || !p->fn) return 0;
    u64 (*fn)(u64, u64, u64, u64, u64, u64) = (void *)p->fn;
    return fn(sa, stack, start, arg, flags, tid);
}
static void kd_endthreadex(u64 code) { kd_exit_thread(code); }
static void kd_abort(void) { abort(); }

// As in hades_extra's _get_initial_narrow_environment, don't hand Android's
// environment to the executable. The empty vector needs no setup.
static int kd_init_environment(void) { return 0; }

// Windows unsigned long stays 32-bit on x64. Check the magnitude against
// the destination width before applying a leading minus sign.
static int digit_value(wc16 c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    return 36;
}

static u64 parse_unsigned(const wc16 *s, const wc16 **end, int base, u64 limit)
{
    if (end) *end = s;
    if (!s || (base && (base < 2 || base > 36))) { errno = EINVAL; return 0; }
    while (iswspace(*s)) ++s;
    int negative = *s == '-';
    if (negative || *s == '+') ++s;
    if ((!base || base == 16) && *s == '0' && (s[1] == 'x' || s[1] == 'X') &&
        digit_value(s[2]) < 16) {
        base = 16;
        s += 2;
    }
    if (!base) base = *s == '0' ? 8 : 10;
    const wc16 *first = s;
    u64 value = 0;
    int digit, overflow = 0;
    while ((digit = digit_value(*s)) < base) {
        if (value > (limit - digit) / base) overflow = 1;
        else value = value * base + digit;
        ++s;
    }
    if (end && s != first) *end = s;
    if (overflow) { errno = ERANGE; return limit; }
    return negative ? -value & limit : value;
}
static u64 kd_wcstoul(const wc16 *s, const wc16 **end, int base)
{ return parse_unsigned(s, end, base, UINT32_MAX); }
static u64 kd_wcstoui64(const wc16 *s, const wc16 **end, int base)
{ return parse_unsigned(s, end, base, UINT64_MAX); }

// Match the Windows CRT's UTF-16 decimal ranges independently of the
// Android locale. Each entry is the code unit for zero in a run of ten.
static int decimal_digit(wc16 c)
{
    if (c < 128) return c >= '0' && c <= '9' ? c - '0' : -1;
    static const wc16 zeros[] = {
        0x0660, 0x06f0, 0x0966, 0x09e6, 0x0a66, 0x0ae6, 0x0b66, 0x0c66,
        0x0ce6, 0x0d66, 0x0e50, 0x0ed0, 0x0f20, 0x1040, 0x17e0, 0x1810, 0xff10
    };
    for (size_t i = 0; i < sizeof zeros / sizeof zeros[0] && c >= zeros[i]; ++i)
        if (c - zeros[i] < 10) return c - zeros[i];
    return -1;
}

static int decimal_space(wc16 c)
{
    return c == ' ' || (c >= '\t' && c <= '\r') || c == 0x85 || c == 0xa0 ||
           c == 0x1680 || c == 0x180e || (c >= 0x2000 && c <= 0x200a) ||
           c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}

static u64 signed_decimal(const wc16 *s, u64 positive_max)
{
    if (!s) { errno = EINVAL; return 0; }
    while (decimal_space(*s)) ++s;
    int negative = *s == '-';
    if (negative || *s == '+') ++s;
    // Accumulate the magnitude unsigned so INT64_MIN also fits exactly.
    u64 limit = positive_max + negative, value = 0;
    int digit;
    while ((digit = decimal_digit(*s)) >= 0) {
        if (value > (limit - digit) / 10) {
            errno = ERANGE;
            value = limit;
            break;
        }
        value = value * 10 + digit;
        ++s;
    }
    return negative ? -value : value;
}
static u64 kd_wtoi64(const wc16 *s) { return signed_decimal(s, INT64_MAX); }
static u32 kd_wtoi(const wc16 *s) { return (u32)signed_decimal(s, INT32_MAX); }

// The generic import bridge only moves integer registers.
static u64 kd_wcstod(const wc16 *text, const wc16 **end)
{
    // The runner uses the C numeric locale. Keep one byte per ASCII
    // code unit so strtod's end pointer maps directly back into UTF-16.
    double value = 0;
    if (end) *end = text;
    if (!text) errno = EINVAL;
    else {
        const wc16 *start = text;
        while (iswspace(*start)) ++start;
        size_t len = 0;
        while (start[len] && start[len] < 128 && !iswspace(start[len])) ++len;
        char local[128], *buf = len < sizeof local ? local : malloc(len + 1);
        if (buf) {
            for (size_t i = 0; i < len; ++i) buf[i] = (char)start[i];
            buf[len] = 0;
            char *stop;
            value = strtod(buf, &stop);
            if (end && stop != buf) *end = start + (stop - buf);
            if (buf != local) free(buf);
        } else errno = ENOMEM;
    }
    memcpy(bx_emu_xmm(bx_current_emu()), &value, sizeof value);
    return 0;
}
static u64 kd_wtof(const wc16 *text) { return kd_wcstod(text, NULL); }

// MS x64 assigns register slots by position. For modf the first argument
// and return value use XMM0, while the second argument arrives in RDX.
#define SPLIT_FP(fn, type) \
static u64 kd_##fn(u64 unused, type *whole) \
{ \
    (void)unused; \
    uint8_t *xmm = bx_emu_xmm(bx_current_emu()); \
    type x, integer; \
    memcpy(&x, xmm, sizeof x); \
    x = fn(x, &integer); \
    memcpy(whole, &integer, sizeof integer); \
    memcpy(xmm, &x, sizeof x); \
    return 0; \
}
SPLIT_FP(modf, double)
SPLIT_FP(modff, float)
#undef SPLIT_FP

#define UNARY_FP(fn, type) \
static u64 kd_##fn(void) \
{ \
    uint8_t *xmm = bx_emu_xmm(bx_current_emu()); \
    type value; \
    memcpy(&value, xmm, sizeof value); \
    value = fn(value); \
    memcpy(xmm, &value, sizeof value); \
    return 0; \
}
UNARY_FP(logf, float)
UNARY_FP(expf, float)
UNARY_FP(trunc, double)
UNARY_FP(truncf, float)
UNARY_FP(acosf, float)
UNARY_FP(asinf, float)
UNARY_FP(sinhf, float)
UNARY_FP(log10f, float)
UNARY_FP(exp2, double)
#undef UNARY_FP

static double first_double(void)
{
    double x;
    memcpy(&x, bx_emu_xmm(bx_current_emu()), sizeof x);
    return x;
}
static u64 kd_frexp(u64 unused, int *exponent)
{
    (void)unused;
    double x = frexp(first_double(), exponent);
    memcpy(bx_emu_xmm(bx_current_emu()), &x, sizeof x);
    return 0;
}
static int kd_finite(void) { return isfinite(first_double()) != 0; }
static int kd_isnan(void) { return isnan(first_double()) != 0; }
static int kd_dsign(void) { return signbit(first_double()) ? 0x8000 : 0; }
static int kd_fpclass(void)
{
    double x = first_double();
    u64 bits;
    memcpy(&bits, &x, sizeof bits);
    int negative = signbit(x) != 0;
    switch (fpclassify(x)) { // The _FPCLASS_ values in float.h.
        case FP_NAN: return bits & 0x8000000000000 ? 0x2 : 0x1;
        case FP_INFINITE: return negative ? 0x4 : 0x200;
        case FP_ZERO: return negative ? 0x20 : 0x40;
        case FP_SUBNORMAL: return negative ? 0x10 : 0x80;
        default: return negative ? 0x8 : 0x100;
    }
}
static void *kd_rt_dynamic_cast(const void *slot, int32_t vfptr, const void *source,
                                const void *target, int reference)
{
    void *result = kd_dynamic_cast(slot, vfptr, source, target);
    // A failed cast to a reference throws std::bad_cast on Windows.
    if (!result && reference) fprintf(stderr, "[crt] a cast to a reference failed; C++ throw is not supported\n");
    return result;
}
static char *kd_strerror(int err) { return strerror(err); }
static int kd_rand_s(unsigned *out)
{
    if (!out) return EINVAL;
    ssize_t r = getrandom(out, sizeof *out, 0);
    if (r != (ssize_t)sizeof *out) { *out = (unsigned)rand(); }
    return 0;
}
static size_t kd_strftime(char *dst, size_t max, const char *fmt, const struct tm *tm)
{ return strftime(dst, max, fmt, tm); }
static size_t kd_wcsftime(wc16 *dst, size_t max, const wc16 *fmt, const struct tm *tm)
{
    char *f = w2u_alloc(fmt);
    char tmp[256];
    size_t n = strftime(tmp, sizeof tmp, f, tm);
    free(f);
    if (!dst || !max) return n;
    wc16 *w = u2w_dup(tmp);
    size_t len = w16len(w);
    if (len >= max) { free(w); return 0; }
    memcpy(dst, w, (len + 1) * 2);
    free(w);
    return len;
}
static char *kd_strdup_libc(const char *s) { return strdup(s); }
static int kd_strcoll_wrap(const char *a, const char *b) { return strcoll(a, b); }
static size_t kd_strxfrm_wrap(char *d, const char *s, size_t n) { return strxfrm(d, s, n); }
static size_t kd_strnlen_wrap(const char *s, size_t n) { return strnlen(s, n); }

// UCRT setjmp/longjmp are supplied by the VCRUNTIME140 table in crt.c; the
// import hook in probe.c also aliases the api-ms-win-crt-private names to it.

// UCRT exposes addresses of writable globals. Never hand out bionic's own
// tzname array or a pointer to its LP64 long (Windows long is 32 bits).
static pthread_mutex_t zone_lock = PTHREAD_MUTEX_INITIALIZER;
static int zone_ready;
static char zone_text[2][64];
static char *zone_names[2] = {zone_text[0], zone_text[1]};
static int32_t zone_west, zone_daylight;

static void refresh_zone(int force)
{
    pthread_mutex_lock(&zone_lock);
    if (force || !zone_ready) {
        tzset();
        const char *standard = tzname[0] && *tzname[0] ? tzname[0] : "UTC";
        const char *summer = daylight && tzname[1] ? tzname[1] : "";
        // Repeated _tzset calls need not rewrite buffers in use on workers.
        if (strcmp(zone_text[0], standard))
            snprintf(zone_text[0], sizeof zone_text[0], "%s", standard);
        if (strcmp(zone_text[1], summer))
            snprintf(zone_text[1], sizeof zone_text[1], "%s", summer);
        if (zone_west != timezone) zone_west = (int32_t)timezone;
        if (zone_daylight != !!daylight) zone_daylight = !!daylight;
        zone_ready = 1;
    }
    pthread_mutex_unlock(&zone_lock);
}

static void kd_tzset(void) { refresh_zone(1); }
static char **kd_tzname(void) { refresh_zone(0); return zone_names; }
static int32_t *kd_timezone(void) { refresh_zone(0); return &zone_west; }
static int32_t *kd_daylight(void) { refresh_zone(0); return &zone_daylight; }

#define CRTD(part, name, fn) {"api-ms-win-crt-" part "-l1-1-0.dll", name, (void *)(fn), 0}
bx_import_t kd_crt_table[] = {
    CRTD("stdio", "__p__commode", kd_commode), CRTD("stdio", "__p__fmode", kd_fmode),
    CRTD("stdio", "_set_fmode", kd_set_fmode),
    CRTD("heap", "_set_new_mode", kd_set_new_mode), CRTD("heap", "_query_new_mode", kd_query_new_mode),
    CRTD("locale", "_configthreadlocale", kd_configthreadlocale),
    CRTD("runtime", "_set_app_type", kd_set_app_type), CRTD("runtime", "_query_app_type", kd_get_app_type),
    CRTD("runtime", "_configure_narrow_argv", kd_configure_argv),
    CRTD("runtime", "_initialize_narrow_environment", kd_init_environment),
    CRTD("runtime", "__p___argc", kd_argc), CRTD("runtime", "__p___argv", kd_argv),
    CRTD("runtime", "_get_narrow_winmain_command_line", kd_winmain_args),
    CRTD("runtime", "_register_thread_local_exe_atexit_callback", kd_register_tls_dtor),
    CRTD("runtime", "_crt_atexit", kd_atexit), CRTD("runtime", "_crt_at_quick_exit", kd_at_quick_exit),
    CRTD("runtime", "quick_exit", kd_quick_exit), CRTD("runtime", "_c_exit", kd_c_exit),
    CRTD("runtime", "_set_invalid_parameter_handler", kd_set_invalid_parameter_handler),
    CRTD("runtime", "_invalid_parameter_noinfo_noreturn", kd_invalid_parameter),
    {"VCRUNTIME140.dll", "__std_exception_copy", (void *)kd_exception_copy, 0},
    {"VCRUNTIME140.dll", "__std_type_info_name", (void *)kd_type_name, 0},
    {"VCRUNTIME140.dll", "__std_type_info_hash", (void *)kd_type_hash, 0},
    {"VCRUNTIME140.dll", "__std_type_info_destroy_list", (void *)kd_type_destroy_list, 0},
    {"VCRUNTIME140.dll", "__RTtypeid", (void *)kd_typeid, 0},
    {"VCRUNTIME140.dll", "__RTDynamicCast", (void *)kd_rt_dynamic_cast, 0},
    {"VCRUNTIME140.dll", "__RTCastToVoid", (void *)kd_cast_to_void, 0},
    {"VCRUNTIME140.dll", "__C_specific_handler", (void *)seh_c_specific_handler, 0},
    {"VCRUNTIME140.dll", "__std_exception_destroy", (void *)kd_exception_destroy, 0},
    {"VCRUNTIME140.dll", "_set_purecall_handler", (void *)kd_set_purecall_handler, 0},
    {"VCRUNTIME140.dll", "_purecall", (void *)kd_purecall, 0},
    CRTD("runtime", "exit", kd_exit), CRTD("runtime", "_cexit", kd_cexit),
    CRTD("math", "logf", kd_logf), CRTD("math", "expf", kd_expf),
    CRTD("math", "modf", kd_modf), CRTD("math", "modff", kd_modff),
    CRTD("math", "acosf", kd_acosf), CRTD("math", "asinf", kd_asinf),
    CRTD("math", "sinhf", kd_sinhf), CRTD("math", "log10f", kd_log10f),
    CRTD("math", "exp2", kd_exp2), CRTD("math", "frexp", kd_frexp),
    CRTD("math", "_finite", kd_finite), CRTD("math", "_isnan", kd_isnan),
    CRTD("math", "_dsign", kd_dsign), CRTD("math", "_fpclass", kd_fpclass),
    CRTD("math", "trunc", kd_trunc), CRTD("math", "truncf", kd_truncf),
    CRTD("convert", "wcstod", kd_wcstod), CRTD("convert", "_wtof", kd_wtof),
    CRTD("convert", "wcstoul", kd_wcstoul), CRTD("convert", "_wcstoui64", kd_wcstoui64),
    CRTD("convert", "_wtoi64", kd_wtoi64), CRTD("convert", "_wtoi", kd_wtoi),
    CRTD("convert", "mbrtowc", kd_mbrtowc), CRTD("convert", "mbsrtowcs", kd_mbsrtowcs),
    CRTD("convert", "strtoul", kd_strtoul), CRTD("convert", "strtoull", kd_strtoull),
    CRTD("convert", "wcrtomb", kd_wcrtomb),
    CRTD("environment", "getenv", kd_getenv),
    CRTD("filesystem", "_fstat64", kd_fstat64), CRTD("filesystem", "_lock_file", kd_lock_file),
    CRTD("filesystem", "_unlock_file", kd_unlock_file),
    CRTD("locale", "___mb_cur_max_func", kd_mb_cur_max), CRTD("locale", "localeconv", kd_localeconv),
    CRTD("locale", "setlocale", kd_setlocale),
    CRTD("math", "fmaxf", kd_fmaxf), CRTD("math", "fminf", kd_fminf),
    CRTD("math", "_fdopen", kd_fdopen),
    CRTD("runtime", "_assert", kd_assert), CRTD("runtime", "_beginthreadex", kd_beginthreadex),
    CRTD("runtime", "_endthreadex", kd_endthreadex), CRTD("runtime", "_exit", kd_exit_crt),
    CRTD("runtime", "abort", kd_abort), CRTD("runtime", "strerror", kd_strerror),
    CRTD("stdio", "__stdio_common_vfwprintf", kd_vfwprintf),
    CRTD("stdio", "__stdio_common_vswprintf", win_vswprintf),
    CRTD("string", "wcsncpy", win_wcsncpy),
    CRTD("string", "wcsncmp", kd_wcsncmp), CRTD("string", "_wcsnicmp", kd_wcsnicmp),
    CRTD("string", "wcschr", kd_wcschr), CRTD("string", "wcsrchr", kd_wcsrchr),
    CRTD("string", "wcsstr", kd_wcsstr), CRTD("string", "iswalpha", kd_iswalpha),
    CRTD("string", "iswalnum", kd_iswalnum), CRTD("string", "iswupper", kd_iswupper),
    CRTD("string", "iswlower", kd_iswlower), CRTD("string", "iswxdigit", kd_iswxdigit),
    CRTD("stdio", "_get_osfhandle", kd_get_osfhandle), CRTD("stdio", "_setmode", kd_rmode),
    CRTD("stdio", "_wfopen", kd_wfopen), CRTD("stdio", "_wfopen_s", kd_wfopen_s),
    CRTD("stdio", "fclose", kd_fclose), CRTD("stdio", "fflush", kd_fflush),
    CRTD("stdio", "fputc", kd_fputc), CRTD("stdio", "fputs", kd_fputs),
    CRTD("stdio", "fputwc", kd_fputwc), CRTD("stdio", "fread", kd_fread),
    CRTD("stdio", "fwrite", kd_fwrite), CRTD("stdio", "getc", kd_getc),
    CRTD("stdio", "getwc", kd_getwc), CRTD("stdio", "putc", kd_putc),
    CRTD("stdio", "putwc", kd_putwc), CRTD("stdio", "setvbuf", kd_setvbuf),
    CRTD("stdio", "ungetc", kd_ungetc), CRTD("stdio", "ungetwc", kd_ungetwc),
    CRTD("stdio", "fopen", kd_fopen), CRTD("stdio", "fseek", kd_fseek),
    CRTD("stdio", "ftell", kd_ftell), CRTD("stdio", "_write", kd_write_fd),
    CRTD("stdio", "_read", kd_read_fd), CRTD("stdio", "_lseeki64", kd_lseeki64),
    CRTD("stdio", "_ftelli64", kd_ftelli64), CRTD("stdio", "_fseeki64", kd_fseeki64),
    CRTD("stdio", "_fileno", kd_fd_fileno),
    CRTD("string", "iswctype", kd_iswctype), CRTD("string", "_wcsicmp", kd_wcsicmp),
    CRTD("string", "strcoll", kd_strcoll_wrap), CRTD("string", "strnlen", kd_strnlen_wrap),
    CRTD("string", "strxfrm", kd_strxfrm_wrap), CRTD("string", "towlower", kd_towlower),
    CRTD("string", "towupper", kd_towupper), CRTD("string", "wcscmp", kd_wcscmp),
    CRTD("string", "wcscoll", kd_wcscoll), CRTD("string", "wcslen", kd_wcslen),
    CRTD("string", "wcsnlen", kd_wcsnlen), CRTD("string", "wcsxfrm", kd_wcsxfrm),
    CRTD("string", "wctype", kd_wctype), CRTD("string", "_strdup", kd_strdup_libc),
    CRTD("time", "strftime", kd_strftime), CRTD("time", "wcsftime", kd_wcsftime),
    CRTD("time", "_tzset", kd_tzset), CRTD("time", "__tzname", kd_tzname),
    CRTD("time", "__timezone", kd_timezone), CRTD("time", "__daylight", kd_daylight),
    CRTD("utility", "rand_s", kd_rand_s),
    {0}
};
