#ifndef HADES_MOVIE_PATH_H
#define HADES_MOVIE_PATH_H

#include <stddef.h>
#include <string.h>
#include <strings.h>

// PortHub installs movies under Content/Movies/720p. Some engine lookups
// still start at Content/Movies; only use this fallback when the original
// path fails. Returns 0 if path is not under Content/Movies or already 720p.
static inline int movie_720p_fallback(const char *path, char *out, size_t size)
{
    if (!path || !out || !size || strncasecmp(path, "Content", 7)) return 0;
    const char *p = path + 7;
    if (*p != '/' && *p != '\\') return 0;
    char sep = *p++;
    if (strncasecmp(p, "Movies", 6)) return 0;
    p += 6;
    if (*p != '/' && *p != '\\') return 0;
    ++p;
    if (!*p) return 0;
    if (!strncasecmp(p, "720p", 4) && (p[4] == '/' || p[4] == '\\' || !p[4])) return 0;
    size_t dir = (size_t)(p - path), rest = strlen(p);
    if (dir + 5 + rest >= size) return 0;
    memcpy(out, path, dir);
    memcpy(out + dir, "720p", 4);
    out[dir + 4] = sep;
    memcpy(out + dir + 5, p, rest + 1);
    return 1;
}

#endif
