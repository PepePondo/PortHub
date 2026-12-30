// MS x64 va_list is a sequence of eight-byte slots, not an ARM va_list.
// Keep lengths and precision in UTF-16 code units, including surrogate pairs.
#include "wide.h"
#include <limits.h>
#include <wchar.h>

WCHAR16 *win_wcsncpy(WCHAR16 *out, const WCHAR16 *src, size_t count)
{
    size_t i = 0;
    for (; i < count && src[i]; ++i) out[i] = src[i];
    for (; i < count; ++i) out[i] = 0;
    return out;
}

typedef struct { WCHAR16 *dst; size_t cap, used; } writer;

static void emit(writer *w, WCHAR16 c)
{
    if (w->used < w->cap) w->dst[w->used] = c;
    ++w->used;
}

static void pad(writer *w, size_t count)
{
    size_t end = w->used + count;
    while (w->used < end && w->used < w->cap) emit(w, ' ');
    w->used = end;
}

static int field(const WCHAR16 **fmt, const u64 **args, int *value)
{
    if (**fmt == '*') {
        if (!*args) return 0;
        *value = (int32_t)*(*args)++;
        ++*fmt;
        return *value != INT_MIN;
    }
    *value = 0;
    while (**fmt >= '0' && **fmt <= '9') {
        int digit = *(*fmt)++ - '0';
        if (*value > (INT_MAX - digit) / 10) return 0;
        *value = *value * 10 + digit;
    }
    return 1;
}

static void narrow(writer *w, const char *s, size_t limit)
{
    mbstate_t state = {0};
    while (limit && *s) {
        wchar_t cp;
        size_t bytes = mbrtowc(&cp, s, MB_CUR_MAX, &state);
        if (bytes == (size_t)-1 || bytes == (size_t)-2) {
            cp = 0xfffd;
            bytes = 1;
            memset(&state, 0, sizeof state);
        }
        s += bytes;
        if ((unsigned)cp >= 0x10000) {
            if (limit < 2) break;
            cp -= 0x10000;
            emit(w, 0xd800 + (cp >> 10));
            cp = 0xdc00 + (cp & 1023);
            --limit;
        }
        emit(w, (WCHAR16)cp);
        --limit;
    }
}

enum length { NORMAL, BYTE, SHORT, LONG, LARGE, WIDE };

static int format(writer *w, u64 options, const WCHAR16 *fmt, const u64 *args)
{
    while (*fmt) {
        if (w->used >= INT_MAX) return -1;
        if (*fmt != '%') { emit(w, *fmt++); continue; }
        ++fmt;
        if (*fmt == '%') { emit(w, *fmt++); continue; }
        char spec[24] = "%";
        size_t pos = 1;
        while (*fmt && *fmt < 128 && strchr("-+ #0", *fmt)) {
            if (pos >= 10) return -1;
            spec[pos++] = (char)*fmt++;
        }
        int width, precision = -1;
        if (!field(&fmt, &args, &width)) return -1;
        if (*fmt == '.') {
            ++fmt;
            if (!field(&fmt, &args, &precision)) return -1;
        }
        enum length length = NORMAL;
        switch (*fmt) {
        case 'h': ++fmt; length = SHORT; if (*fmt == 'h') { ++fmt; length = BYTE; } break;
        case 'l': ++fmt; length = LONG; if (*fmt == 'l') { ++fmt; length = LARGE; } break;
        case 'w': case 'T': ++fmt; length = WIDE; break;
        case 'I':
            ++fmt;
            if (fmt[0] == '3' && fmt[1] == '2') fmt += 2;
            else {
                if (fmt[0] == '6' && fmt[1] == '4') fmt += 2;
                length = LARGE;
            }
            break;
        case 't': case 'z': case 'j': ++fmt; length = LARGE; break;
        case 'L': ++fmt; break; // MS long double is double.
        }
        if (!*fmt || *fmt >= 128 || !args) return -1;
        char code = (char)*fmt++;
        if (!strchr("sScCdiuoxXpfFeEgGaA", code)) return -1;
        u64 arg = *args++;
        if (strchr("sScC", code)) {
            int left = width < 0 || strchr(spec, '-');
            if (width < 0) width = -width;
            int wide = length == LONG || length == WIDE ||
                (length == NORMAL && (!!(options & 4) == (code == 's' || code == 'c')));
            WCHAR16 ch = wide ? (WCHAR16)arg : (unsigned char)arg;
            const WCHAR16 *text = (const WCHAR16 *)arg;
            const char *str = NULL;
            size_t n = 0, limit = precision < 0 ? INT_MAX : precision;
            if (code == 'c' || code == 'C') {
                text = &ch;
                n = 1;
            } else if (wide && arg) {
                while (n < limit && text[n]) ++n;
            } else {
                str = arg ? (const char *)arg : "(null)";
                writer measure = {0};
                narrow(&measure, str, limit);
                n = measure.used;
            }
            size_t spaces = (size_t)width > n ? width - n : 0;
            if (!left) pad(w, spaces);
            if (str) narrow(w, str, limit);
            else for (size_t i = 0; i < n; ++i) emit(w, text[i]);
            if (left) pad(w, spaces);
        } else {
            // Build a single validated host conversion. Never pass guest
            // pointers or guest format strings through to host printf.
            if (abs(width) > 65536 || precision > 65536) return -1;
            int floating = strchr("fFeEgGaA", code) != NULL;
            int sign = code == 'd' || code == 'i';
            if (code == 'p') { length = LARGE; precision = 16; code = 'X'; }
            strcat(spec, floating ? "*.*" : "*.*ll");
            spec[strlen(spec)] = code;
            if (!floating && length != LARGE) {
                if (length == BYTE) arg = sign ? (u64)(int8_t)arg : (uint8_t)arg;
                else if (length == SHORT) arg = sign ? (u64)(int16_t)arg : (uint16_t)arg;
                else arg = sign ? (u64)(int32_t)arg : (uint32_t)arg;
            }
            double d;
            memcpy(&d, &arg, sizeof d);
            char buf[128], *tmp = buf;
            size_t size = sizeof buf;
            for (;;) {
                int n = floating ? snprintf(tmp, size, spec, width, precision, d) :
                    sign ? snprintf(tmp, size, spec, width, precision, (long long)arg) :
                           snprintf(tmp, size, spec, width, precision, (unsigned long long)arg);
                if (n < 0) { if (tmp != buf) free(tmp); return -1; }
                if ((size_t)n < size) {
                    for (int i = 0; i < n; ++i) emit(w, (unsigned char)tmp[i]);
                    if (tmp != buf) free(tmp);
                    break;
                }
                if (tmp != buf) { free(tmp); return -1; }
                size = (size_t)n + 1;
                tmp = malloc(size);
                if (!tmp) return -1;
            }
        }
    }
    return w->used <= INT_MAX ? (int)w->used : -1;
}

int win_vswprintf(u64 flags, WCHAR16 *out, size_t cap, const WCHAR16 *fmt,
                  void *locale, const u64 *args)
{
    (void)locale;
    writer w = {out, out ? cap : 0, 0};
    int n = fmt ? format(&w, flags, fmt, args) : -1;
    if (!out) return n;
    if (n < 0) { if (cap) out[0] = 0; return -1; }
    if (w.used < cap) out[w.used] = 0;
    else if (flags & 1) return w.used > cap ? -1 : n; // legacy exact fit has no NUL
    else {
        if (cap) out[cap - 1] = 0;
        if (!(flags & 2)) return cap ? -2 : -1;
    }
    return n;
}
