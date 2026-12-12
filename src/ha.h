/* Verbindung zu Home Assistant. Ein eigener Thread fragt die Zustaende ab und
 * fuehrt Schaltbefehle aus, damit die Oberflaeche nie auf das Netz wartet. */
#ifndef HA_H
#define HA_H

#define MAX_ENT 400
#define MAX_CAT 2500
#define NO_VALUE (-10000.f)

typedef struct {
    char id[96];
    char name[48];
    char state[48];       /* leer = noch nichts empfangen */
    char unit[12];
    char dclass[20];
    long long changed;    /* letzte Aenderung, bei Szenen letzter Aufruf (UTC) */
    float a, b, step;     /* Heizung: Ist, Soll, Schritt - Rollo: a = Position */
} Entity;

enum { CONN_SETUP, CONN_WAIT, CONN_OK, CONN_ERROR };

typedef struct {
    Entity e[MAX_ENT];
    int n;
    int conn;
    char error[96];
    long long local_time; /* Ortszeit von HA in Sekunden, 0 = unbekannt */
    double local_at;      /* mono_now() beim Empfang */
    unsigned cmd_failed;  /* zaehlt fehlgeschlagene Befehle */
    char cmd_error[96];
} Model;

typedef struct { char id[96], name[48], area[32], dclass[20]; } CatItem;
enum { CAT_NONE, CAT_LOADING, CAT_READY, CAT_FAILED };

typedef struct { char host[160]; char token[512]; int poll, lang, standby; /* Minuten, 0 = nie */ } Config;

double mono_now(void);

int  config_load(const char *path, Config *c);     /* 0 = Datei gelesen */
int  config_save(const char *path, const Config *c);

int  ha_start(void);
void ha_stop(void);
void ha_configure(const Config *c);                /* auch im laufenden Betrieb */
void ha_set_entities(char (*ids)[96], int n);      /* alle Geraete aller Seiten */
void ha_set_visible(const int *idx, int n);        /* diese werden im Takt abgefragt */
void ha_set_idle(int on);                          /* 1 = seltener abfragen, 0 = sofort wieder im Takt */
void ha_snapshot(Model *m);

/* service: "light/turn_on". extra: weitere JSON-Felder oder NULL. 0 = angenommen. */
int  ha_call(const char *service, const int *idx, int n, const char *extra);

/* Geraetekatalog fuer Einrichtung und Editor. Waehrend CAT_LOADING nicht lesen. */
void ha_catalog_request(void);
int  ha_catalog_state(void);
extern CatItem *catalog;
extern int catalog_n;

#endif
