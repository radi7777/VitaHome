/* Was nur die Vita kann; fuer den Test am Mac gibt es host/platform_host.c. */
#ifndef PLATFORM_H
#define PLATFORM_H
enum { TI_TEXT, TI_URL, TI_PASSWORD };
int      text_input_open(const char *title, const char *initial, int max, int type);
int      text_input_poll(char *out, int size);   /* 0 laeuft noch, 1 fertig, -1 abgebrochen */
int      plat_ip(char *out, int size);           /* 0 = ok */
unsigned plat_random(void);
int      plat_german(void);              /* Systemsprache ist Deutsch */
#endif
