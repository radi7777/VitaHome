#include <ctype.h>
#include <string.h>
#include "util.h"

void copy_text(char *dst, size_t size, const char *src)
{
    size_t n = strlen(src);
    if (n >= size) {
        n = size - 1;
        while (n && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
    }
    memmove(dst, src, n);
    dst[n] = 0;
}

char *trim(char *s)
{
    char *e;
    while (isspace((unsigned char)*s)) s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

void split(char *s, char sep, char **f, int n)
{
    static char none[1];
    for (int i = 0; i < n; i++) {
        char *p;
        f[i] = s ? s : none;
        none[0] = 0;
        p = s && i < n - 1 ? strchr(s, sep) : NULL;
        if (p) *p++ = 0;
        s = p;
    }
}
