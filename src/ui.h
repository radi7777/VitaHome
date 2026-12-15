#ifndef UI_H
#define UI_H

#include "ha.h"

typedef struct {
    int battery;          /* Prozent, -1 = unbekannt */
    int charging;
    int wifi;             /* 1 = verbunden */
    long long local_time; /* Uhr der Vita, bis HA die Zeit liefert */
} SysInfo;

enum { K_LEFT, K_RIGHT, K_UP, K_DOWN, K_OK, K_BACK, K_MINUS, K_PLUS, K_PREV, K_NEXT, K_MENU };

void ui_init(void);
void ui_reload(void);                     /* nach Aenderungen an dash */
void ui_draw(const Model *m, const SysInfo *s);
void ui_pointer(int x, int y, int down);  /* jeden Frame, auch beim Loslassen */
void ui_key(int key);
void ui_goto_page(int page);
int  ui_page(void);
int  ui_screens(void);                          /* Bildschirme insgesamt */
void ui_say(const char *s, unsigned color);

/* menu.c */
void menu_init(const char *config_path, const char *dash_path);
void menu_open(void);
int  menu_active(void);
int  menu_typing(void);                   /* Bildschirmtastatur ist offen */
int  menu_standby(void);                  /* Minuten bis zum Standby, 0 = gerade nicht */
void menu_draw(const Model *m);
void menu_pointer(int x, int y, int down);
void menu_key(int key);

#endif
