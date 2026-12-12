/* Kleine Webseite zum Eintippen von Adresse und Token am Handy oder Rechner.
 * Laeuft nur, solange der Bildschirm dafuer offen ist, und verlangt den Code,
 * der auf der Vita steht. */
#ifndef WEBSETUP_H
#define WEBSETUP_H
#include "ha.h"
#define WEB_PORT 8080
int  web_start(const Config *current);           /* 0 = ok */
void web_stop(void);
const char *web_code(void);
int  web_poll(Config *c);                        /* 1 = neue Zugangsdaten in c */
#endif
