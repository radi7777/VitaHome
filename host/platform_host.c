#include <stdio.h>
#include <stdlib.h>
#include "../src/platform.h"
#include "../src/util.h"
const char *host_input;            /* naechste "getippte" Eingabe */
int text_input_open(const char *t, const char *i, int m, int ty) { (void)t; (void)i; (void)m; (void)ty; return 0; }
int text_input_poll(char *o, int s) { if (!host_input) return -1; copy_text(o, s, host_input); host_input = NULL; return 1; }
int plat_ip(char *o, int s) { snprintf(o, s, "127.0.0.1"); return 0; }
unsigned plat_random(void) { return arc4random(); }
int host_german = 1;
int plat_german(void) { return host_german; }
