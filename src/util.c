#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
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

/* Zahl mit hoechstens max, -1 = keine. Setzt *s hinter die Ziffern. */
static int number(const char **s, int max)
{
    int v = 0;
    if (!isdigit((unsigned char)**s)) return -1;
    for (; isdigit((unsigned char)**s); (*s)++)
        if ((v = v * 10 + (**s - '0')) > max) return -1;
    return v;
}

int ip_address(const char *in, char *out, size_t size)
{
    int ip[4], port = 0, https = 0;
    char b[40];

    while (isspace((unsigned char)*in)) in++;
    if (!strncasecmp(in, "http://", 7)) in += 7;
    else if (!strncasecmp(in, "https://", 8)) { in += 8; https = 1; }
    for (int i = 0; i < 4; i++) {
        if (i && *in++ != '.') return -1;
        if ((ip[i] = number(&in, 255)) < 0) return -1;
    }
    if (!ip[0]) return -1;
    if (*in == ':') {
        in++;
        if ((port = number(&in, 65535)) < 1) return -1;
    }
    while (isspace((unsigned char)*in)) in++;
    if (*in && *in != '/') return -1;
    if (!port) port = https ? 443 : 8123;
    snprintf(b, sizeof(b), "%s%d.%d.%d.%d:%d", https ? "https://" : "", ip[0], ip[1], ip[2], ip[3], port);
    if (strlen(b) >= size) return -1;
    strcpy(out, b);
    return 0;
}
