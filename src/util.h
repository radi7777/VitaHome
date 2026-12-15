#ifndef UTIL_H
#define UTIL_H
#include <stddef.h>
/* Kopiert und kuerzt, ohne ein UTF-8-Zeichen zu zerteilen. */
void  copy_text(char *dst, size_t size, const char *src);
char *trim(char *s);
/* Zerlegt s am Trenner, fehlende Felder sind leer. */
void  split(char *s, char sep, char **f, int n);
/* Prueft eine IPv4-Adresse und schreibt sie als "1.2.3.4:8123" nach out. Namen wie
 * homeassistant.local kann die Vita nicht aufloesen. http:// und Pfad fallen weg,
 * https:// geht (noch) nicht: IP_HTTPS. 0 = gueltig, sonst bleibt out unveraendert. */
#define IP_HTTPS (-2)
int   ip_address(const char *in, char *out, size_t size);
#endif
