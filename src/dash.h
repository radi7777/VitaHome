/* Dashboards: Seiten > Gruppen > Kacheln. Gespeichert als Textdatei, damit man
 * sie auch am Rechner bearbeiten und weitergeben kann. */
#ifndef DASH_H
#define DASH_H

#include <stddef.h>
#include "ha.h"

#define MAX_PAGES  24
#define MAX_GROUPS 8
#define MAX_TILES  32

#define ID_ALLOFF  "@alloff"      /* schaltet alle Lampen der Gruppe aus */
#define ID_EMPTY   "?"            /* Platzhalter fuer ein fehlendes Geraet */

enum { SZ_S, SZ_W, SZ_T, SZ_L, SZ_COUNT };      /* 1x1, 2x1, 1x2, 2x2 Zellen */

#define TF_CONFIRM      1         /* vor jedem Schalten nachfragen */
#define TF_CONFIRM_OFF  2         /* nur vor dem Ausschalten */
#define TF_SLOW         4         /* Geraet braucht lange (Beamer) */
#define TF_ONLY_ON      8         /* Eingangswahl: Tippen schaltet ein, die anderen der Gruppe aus */
#define TF_READONLY    16         /* nur Anzeige */

enum { GC_GREEN, GC_AMBER, GC_RED, GC_CYAN, GC_COUNT };

typedef struct {
    char id[96];
    /* Auswahl (input_select): Tippen setzt id auf opt. Aktiv ist die Kachel, wenn
     * das Geraet sid auf sopt steht - ohne sid, wenn id selbst auf opt steht.
     * Datei: input_select.tablet=T1 @ input_select.aktive_szene=Relax */
    char opt[40], sid[96], sopt[40];
    char name[40];                /* leer = Name aus Home Assistant */
    short icon;                   /* -1 = passend zum Geraet */
    unsigned char size, flags;
    /* Anzeigeinstrument: gn Farbabschnitte zwischen den Grenzen g[0..gn], 0 = keins */
    unsigned char gn, gc[3];      /* Farben: GC_... */
    float g[4];
    short ent, sent;              /* Index von id und sid in Model.e, -1 = keiner */
} Tile;

typedef struct { char title[32]; int n; Tile t[MAX_TILES]; } Group;
typedef struct { char title[32]; short icon; int n; Group g[MAX_GROUPS]; } Page;
typedef struct { int n; Page p[MAX_PAGES]; } Dash;

extern Dash dash;

int   dash_load(const char *path);                  /* Anzahl Seiten, -1 = keine Datei */
int   dash_save(const char *path);                  /* 0 = ok */
void  dash_bind(void);                              /* Geraete bei ha.c anmelden */
Page *dash_add_page(const char *title, int icon);
void  dash_remove_page(int i);
int   dash_move_page(int i, int dir);               /* neue Position */
int   dash_from_area(const char *area);             /* aus dem Katalog; Seitennummer oder -1 */
Tile *dash_find(Page *p, const char *id);
int   dash_add_device(Page *p, const CatItem *c);   /* 0 = ok */
void  dash_remove_tile(Page *p, int g, int t);
void  dash_remove_device(Page *p, const char *id);
void  dash_move_tile(Page *p, int *g, int *t, int dir);

int   icon_by_name(const char *name);               /* -1 = unbekannt */
int   icon_for_area(const char *title);
int   icon_for_device(const char *id, const char *dclass, int on);
int   in_domain(const char *id, const char *domain);

/* Ueberschrift; die von der App vergebenen in der eingestellten Sprache */
const char *dash_group_title(const Group *g);
void dash_short_name(char *out, size_t size, const char *name, const char *room);
#endif
