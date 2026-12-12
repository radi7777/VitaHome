#ifndef UTIL_H
#define UTIL_H
#include <stddef.h>
/* Kopiert und kuerzt, ohne ein UTF-8-Zeichen zu zerteilen. */
void  copy_text(char *dst, size_t size, const char *src);
char *trim(char *s);
/* Zerlegt s am Trenner, fehlende Felder sind leer. */
void  split(char *s, char sep, char **f, int n);
#endif
