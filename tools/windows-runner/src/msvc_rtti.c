// MSVC x64 RTTI for the Windows runner. Do not pass Windows descriptors
// or their decorated names to the Android C++ runtime.
#include "msvc_rtti.h"
#include "bx.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The common type encodings used by type_info::name(). Store qualified
// components separately because MSVC emits the innermost name first.
// Unsupported or oversized encodings retain the original decorated name.
typedef struct {
    const char *src;
    char text[4096], pool[4096];
    size_t length, used;
} parser;

typedef struct {
    const char *names[10];
    unsigned count;
} references;

static int append(parser *p, const char *s)
{
    size_t n = strlen(s);
    if (n >= sizeof p->text - p->length) return 0;
    memcpy(p->text + p->length, s, n + 1);
    p->length += n;
    return 1;
}

static const char *remember(parser *p, references *refs, const char *s, size_t n)
{
    if (!n || n >= sizeof p->pool - p->used) return NULL;
    char *copy = p->pool + p->used;
    memcpy(copy, s, n);
    copy[n] = 0;
    p->used += n + 1;
    if (refs->count < 10) refs->names[refs->count++] = copy;
    return copy;
}

static const char *identifier(parser *p, references *refs)
{
    const char *start = p->src;
    const char *end = strchr(start, '@');
    if (!end) return NULL;
    p->src = end + 1;
    return remember(p, refs, start, end - start);
}

static int integer_argument(parser *p)
{
    int negative = *p->src == '?';
    if (negative) ++p->src;
    uint64_t value = 0;
    if (*p->src >= '0' && *p->src <= '9') value = *p->src++ - '0' + 1;
    else {
        while (*p->src >= 'A' && *p->src <= 'P') {
            if (value > UINT64_MAX / 16) return 0;
            value = value * 16 + (*p->src++ - 'A');
        }
        if (*p->src != '@') return 0;
        ++p->src;
    }
    char buf[32];
    snprintf(buf, sizeof buf, "%s%llu", negative ? "-" : "", (unsigned long long)value);
    return append(p, buf);
}

static int parse_type(parser *p, references *refs, unsigned depth);

static const char *component(parser *p, references *refs, unsigned depth)
{
    if (*p->src >= '0' && *p->src <= '9') return refs->names[*p->src++ - '0'];
    if (*p->src != '?') return identifier(p, refs);
    if (p->src[1] != '$') return NULL;
    p->src += 2;
    references local = {0};
    size_t start = p->length;
    const char *name = identifier(p, &local);
    if (!name || !append(p, name) || !append(p, "<")) return NULL;
    for (int i = 0; *p->src != '@'; ++i) {
        if (i && !append(p, ",")) return NULL;
        if (p->src[0] == '$' && p->src[1] == '0') {
            p->src += 2;
            if (!integer_argument(p)) return NULL;
        } else if (!parse_type(p, &local, depth + 1)) return NULL;
    }
    ++p->src;
    if (!append(p, p->text[p->length - 1] == '>' ? " >" : ">")) return NULL;
    const char *result = remember(p, refs, p->text + start, p->length - start);
    p->length = start;
    p->text[start] = 0;
    return result;
}

static int qualified(parser *p, references *refs, unsigned depth)
{
    const char *parts[32];
    size_t n = 0;
    while (*p->src && *p->src != '@') {
        if (n == sizeof parts / sizeof *parts) return 0;
        parts[n] = component(p, refs, depth);
        if (!parts[n++]) return 0;
    }
    if (!n || *p->src != '@') return 0;
    ++p->src;
    while (n) {
        if (!append(p, parts[--n]) || (n && !append(p, "::"))) return 0;
    }
    return 1;
}

static int parse_type(parser *p, references *refs, unsigned depth)
{
    if (depth >= 24 || !*p->src) return 0;
    char c = *p->src++;
    switch (c) {
    case 'X': return append(p, "void");
    case 'C': return append(p, "signed char");
    case 'D': return append(p, "char");
    case 'E': return append(p, "unsigned char");
    case 'F': return append(p, "short");
    case 'G': return append(p, "unsigned short");
    case 'H': return append(p, "int");
    case 'I': return append(p, "unsigned int");
    case 'J': return append(p, "long");
    case 'K': return append(p, "unsigned long");
    case 'M': return append(p, "float");
    case 'N': return append(p, "double");
    case 'O': return append(p, "long double");
    case '_':
        switch (*p->src++) {
        case 'N': return append(p, "bool");
        case 'J': return append(p, "__int64");
        case 'K': return append(p, "unsigned __int64");
        case 'W': return append(p, "wchar_t");
        case 'S': return append(p, "char16_t");
        case 'U': return append(p, "char32_t");
        default: return 0;
        }
    case 'T': case 'U': case 'V': case 'W':
        if (c == 'W' && *p->src++ != '4') return 0;
        return append(p, c == 'T' ? "union " : c == 'U' ? "struct " :
                         c == 'V' ? "class " : "enum ") && qualified(p, refs, depth);
    case '?': case 'P': case 'Q': case 'R': case 'S': case 'A': {
        static const char *const cv[] = {"", " const", " volatile", " const volatile"};
        int ptr64 = *p->src == 'E';
        if (ptr64) ++p->src;
        char qualifier = *p->src++;
        if (qualifier < 'A' || qualifier > 'D' || !parse_type(p, refs, depth + 1)) return 0;
        if (!append(p, cv[qualifier - 'A'])) return 0;
        if (c == '?') return 1;
        if (!append(p, c == 'A' ? " &" : " *")) return 0;
        if (c != 'A' && !append(p, cv[c - 'P'])) return 0;
        return !ptr64 || append(p, " __ptr64");
    }
    default: return 0;
    }
}

static const char *display_name(parser *p, const char *raw)
{
    if (*raw != '.') return raw;
    p->src = raw + 1;
    p->length = p->used = 0;
    references refs = {0};
    return parse_type(p, &refs, 0) && !*p->src ? p->text : raw;
}

// A module's CRT root owns its strings. Maintain the list on the Android
// side, leaving the guest's private list layout untouched. The mutex also
// serializes simultaneous first use by different Windows worker threads.
typedef struct name_entry {
    struct name_entry *next;
    void *root;
    kd_type_data *type;
    char name[];
} name_entry;

static pthread_mutex_t names_lock = PTHREAD_MUTEX_INITIALIZER;
static name_entry *names;

const char *kd_type_name(kd_type_data *type, void *root)
{
    if (!type) return NULL;
    const char *name = __atomic_load_n(&type->display, __ATOMIC_ACQUIRE);
    if (name) return name;
    pthread_mutex_lock(&names_lock);
    name = __atomic_load_n(&type->display, __ATOMIC_RELAXED);
    if (!name) {
        parser p;
        const char *decoded = display_name(&p, type->raw);
        size_t n = strlen(decoded) + 1;
        name_entry *entry = malloc(sizeof *entry + n);
        if (entry) {
            entry->root = root;
            entry->type = type;
            memcpy(entry->name, decoded, n);
            entry->next = names;
            names = entry;
            name = entry->name;
            __atomic_store_n(&type->display, name, __ATOMIC_RELEASE);
        } else name = type->raw;
    }
    pthread_mutex_unlock(&names_lock);
    return name;
}

void kd_type_destroy_list(void *root)
{
    pthread_mutex_lock(&names_lock);
    name_entry **link = &names;
    while (*link) {
        name_entry *entry = *link;
        if (entry->root != root) { link = &entry->next; continue; }
        *link = entry->next;
        if (__atomic_load_n(&entry->type->display, __ATOMIC_RELAXED) == entry->name)
            __atomic_store_n(&entry->type->display, NULL, __ATOMIC_RELEASE);
        free(entry);
    }
    pthread_mutex_unlock(&names_lock);
}

uint64_t kd_type_hash(const kd_type_data *type)
{
    // MSVC x64 hashes the decorated bytes after the leading dot. Equal
    // descriptors in different images must hash alike even before name().
    const unsigned char *s = (const unsigned char *)type->raw;
    if (*s == '.') ++s;
    uint64_t h = UINT64_C(14695981039346656037);
    while (*s) h = (h ^ *s++) * UINT64_C(1099511628211);
    return h ^ (h >> 32);
}

// The pointer immediately before an MSVC vftable identifies the x64
// Complete Object Locator. Resolve relative addresses in its own PE image.
void *kd_typeid(const void *object)
{
    if (!object) return NULL;
    uintptr_t table, locator;
    memcpy(&table, object, sizeof table);
    uintptr_t base = seh_image_base(table);
    if (!base || table - base < sizeof locator) return NULL;
    memcpy(&locator, (void *)(table - sizeof locator), sizeof locator);
    uint32_t col[6];
    if (locator < base || locator > UINTPTR_MAX - sizeof col ||
        seh_image_base(locator + sizeof col - 1) != base) return NULL;
    memcpy(col, (void *)locator, sizeof col);
    if (col[0] != 1 || col[5] != locator - base || !col[3]) return NULL;
    uintptr_t descriptor = base + col[3];
    if (descriptor < base || seh_image_base(descriptor + 2 * sizeof(void *)) != base) return NULL;
    return (void *)descriptor;
}
