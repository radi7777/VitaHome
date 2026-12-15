/* Einstellungen. Jeder Bildschirm ist eine Funktion, die ihre Zeilen jedes Bild
 * neu aufruft; row() zeichnet die Zeile und meldet, ob sie gewaehlt wurde.
 * Wer dabei Daten aendert, kehrt sofort zurueck - das naechste Bild stimmt. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dash.h"
#include "draw.h"
#include "platform.h"
#include "ui.h"
#include "lang.h"
#include "util.h"
#include "websetup.h"

#define LX     60
#define LW     840
#define LTOP   98
#define LBOT   536
#define ROW_H  54

enum { M_MAIN, M_CONN, M_WEB, M_DASHES, M_DASH, M_AREAS, M_ICON, M_PICK_AREA, M_PICK,
       M_TILES, M_TILE, M_DELETE };

static char cfg_path[128], dash_path[128];
static Config cfg;
static int cfg_exists;

static struct { int scr, focus; float scroll; } st[12];
static int depth, active_;
static int row(int ic, const char *label, const char *value);
static int act = -1, idx, count, focus_on, press = -1;
static float scroll;
static int focus;
static const char *title_;
static char title_buf[64];
static int conn;
static const Model *mod;

static int pg, tg, tt;               /* bearbeitete Seite, Gruppe, Kachel */
static int icon_for_tile;
static char area[32];
static int dirty;
static int armed = -1;
static double armed_until;
/* Dashboards mit dem Finger sortieren: am Griff rechts oder nach langem Druck */
#define FIRST_DASH 2                 /* Zeilen vor dem ersten Dashboard */
static int grab = -1, grab_y, grab_off;
static int hold, hold_y;             /* lange gedrueckt, aber noch nicht gezogen: Loslassen = loeschen */
static int want_cat;                 /* 1 = alle Raeume anlegen, sobald gelesen */

enum { ASK_NONE, ASK_HOST, ASK_TOKEN, ASK_PAGE, ASK_NEWPAGE, ASK_TILE, ASK_GROUP, ASK_LOW, ASK_HIGH };
static int asking;

void menu_init(const char *c, const char *d)
{
    copy_text(cfg_path, sizeof(cfg_path), c);
    copy_text(dash_path, sizeof(dash_path), d);
    cfg_exists = !config_load(cfg_path, &cfg) && cfg.host[0] && cfg.token[0];
    lang_set(cfg.lang);
    ha_configure(&cfg);
}

int menu_active(void) { return active_; }
int menu_typing(void) { return asking != ASK_NONE; }

/* Waehrend am Handy das Token eingegeben wird, muss die Webseite erreichbar bleiben. */
int menu_standby(void)
{
    return active_ && st[depth - 1].scr == M_WEB ? 0 : cfg.standby;
}

static void enter(int scr)
{
    if (depth >= (int)(sizeof(st) / sizeof(st[0]))) return;
    if (depth) { st[depth - 1].focus = focus; st[depth - 1].scroll = scroll; }
    st[depth++].scr = scr;
    focus = 0;
    scroll = 0;
    count = 0;
    act = -1;
    armed = -1;
}

void menu_open(void)
{
    if (active_) return;
    active_ = 1;
    depth = 0;
    focus_on = 0;
    enter(M_MAIN);
    if (!cfg_exists) enter(M_CONN);
}

static void back(void)
{
    if (st[depth - 1].scr == M_WEB) web_stop();
    armed = act = -1;
    count = 0;
    if (--depth > 0) {
        focus = st[depth - 1].focus;
        scroll = st[depth - 1].scroll;
        return;
    }
    active_ = 0;
    if (dirty) {
        if (dash_save(dash_path)) ui_say(T("Dashboards konnten nicht gespeichert werden"), RED);
        dirty = 0;
    }
    ui_reload();
}

static void changed(void)
{
    dirty = 1;
    if (!dash_save(dash_path)) dirty = 0;      /* gleich sichern, sonst beim Schliessen */
}

static void ask(int what, const char *title, const char *initial, int max, int type)
{
    if (text_input_open(title, initial, max, type)) ui_say(T("Tastatur ließ sich nicht öffnen"), RED);
    else asking = what;
}

static void save_config(void)
{
    if (config_save(cfg_path, &cfg)) ui_say(T("Einstellungen konnten nicht gespeichert werden"), RED);
    cfg_exists = cfg.host[0] && cfg.token[0];
    ha_configure(&cfg);
}

static void no_spaces(char *s)
{
    char *d = s;
    for (; *s; s++) if ((unsigned char)*s > ' ') *d++ = *s;
    *d = 0;
}

/* Farbverteilungen: 0 schlicht, 1 hoch ist gut, 2 hoch ist schlecht */
static void gauge_set(Tile *t, float lo, float hi, int style)
{
    float d = hi - lo;
    t->gn = style ? 3 : 1;
    t->g[0] = lo;
    t->g[t->gn] = hi;
    t->gc[0] = style == 1 ? GC_RED : style == 2 ? GC_GREEN : GC_CYAN;
    if (!style) return;
    t->g[1] = lo + d * (style == 1 ? .2f : .4f);
    t->g[2] = lo + d * (style == 1 ? .5f : .7f);
    t->gc[1] = GC_AMBER;
    t->gc[2] = style == 1 ? GC_GREEN : GC_RED;
}

/* -1 = eigene Farben aus der Datei */
static int gauge_style(const Tile *t)
{
    for (int i = 0; i < 3; i++) {
        Tile x = *t;
        gauge_set(&x, t->g[0], t->g[t->gn], i);
        if (x.gn == t->gn && !memcmp(x.gc, t->gc, x.gn) && fabsf(x.g[1] - t->g[1]) < .01f * (x.g[x.gn] - x.g[0]) &&
            (x.gn == 1 || fabsf(x.g[2] - t->g[2]) < .01f * (x.g[3] - x.g[0]))) return i;
    }
    return -1;
}

/* Zeilen fuer Sensoren; 1 = etwas wurde gewaehlt */
static int gauge_rows(Tile *t)
{
    static const char *const style[] = { "Einfarbig", "Hoch ist gut", "Hoch ist schlecht" };
    char b[24];
    int st = t->gn ? gauge_style(t) : 0;

    if (row(IC_GAUGE, T("Als Gauge anzeigen"), t->gn ? T("Ja") : T("Nein"))) {
        if (t->gn) t->gn = 0;
        else {
            const char *unit = "";
            for (int i = 0; i < mod->n; i++) if (!strcmp(mod->e[i].id, t->id)) unit = mod->e[i].unit;
            gauge_set(t, 0, !strcmp(unit, "W") ? 4000 : !strcmp(unit, "ppm") ? 2000 : !strcmp(unit, "°C") ? 40 : 100,
                      !strcmp(unit, "ppm") ? 2 : 0);
            t->size = SZ_L;
        }
        changed();
        return 1;
    }
    if (!t->gn) return 0;
    snprintf(b, sizeof(b), "%g", t->g[0]);
    if (row(IC_CHEVRON_DOWN, T("Skala von"), b)) { ask(ASK_LOW, T("Skala von"), b, 12, TI_TEXT); return 1; }
    snprintf(b, sizeof(b), "%g", t->g[t->gn]);
    if (row(IC_CHEVRON_UP, T("Skala bis"), b)) { ask(ASK_HIGH, T("Skala bis"), b, 12, TI_TEXT); return 1; }
    if (row(IC_PALETTE, T("Farben"), st < 0 ? T("Eigene") : T(style[st]))) {
        gauge_set(t, t->g[0], t->g[t->gn], (st + 1) % 3);
        changed();
        return 1;
    }
    return 0;
}

static void answered(const char *s)
{
    char b[600];
    copy_text(b, sizeof(b), s);
    if (asking == ASK_HOST || asking == ASK_TOKEN) {
        no_spaces(b);
        if (asking == ASK_HOST) {
            int bad = ip_address(b, cfg.host, sizeof(cfg.host));
            if (bad) {
                ui_say(bad == IP_HTTPS ? T("https:// geht noch nicht, bitte http:// nehmen, z. B. 192.168.1.10:8123")
                                       : T("Bitte die IP-Adresse eingeben, z. B. 192.168.1.10:8123"), AMBER);
                return;
            }
        } else if (*b) copy_text(cfg.token, sizeof(cfg.token), b);
        save_config();
        return;
    }
    for (char *p = b; *p; p++) if (*p == '|' || *p == '\n' || *p == '\r') *p = ' ';   /* Dateiformat */
    s = trim(b);
    if (asking == ASK_LOW || asking == ASK_HIGH) {
        Tile *t = &dash.p[pg].g[tg].t[tt];
        float lo = t->g[0], hi = t->g[t->gn], v;
        char *end;
        for (char *p = b; *p; p++) if (*p == ',') *p = '.';
        s = trim(b);
        v = strtof(s, &end);
        if (asking == ASK_LOW) lo = v; else hi = v;
        if (end == s || *end || !(lo > -1e7f && hi < 1e7f && lo < hi)) { ui_say(T("Das passt nicht zusammen"), AMBER); return; }
        gauge_set(t, lo, hi, gauge_style(t) < 0 ? 0 : gauge_style(t));
        changed();
        return;
    }
    if (asking == ASK_TILE) copy_text(dash.p[pg].g[tg].t[tt].name, 40, s);
    if (!*s && asking != ASK_TILE) return;
    if (asking == ASK_GROUP) copy_text(dash.p[pg].g[tg].title, 32, s);
    if (asking == ASK_PAGE) copy_text(dash.p[pg].title, 32, s);
    if (asking == ASK_NEWPAGE) {
        if (!dash_add_page(s, -1)) { ui_say(T("Mehr Dashboards gehen nicht"), AMBER); return; }
        pg = dash.n - 1;
        enter(M_DASH);
    }
    changed();
}

/* ----------------------------------------------------------------- Zeilen */

static int row_(int ic, const char *label, const char *value, Color vc, int plain)
{
    int i = idx++, y = LTOP + i * ROW_H - (int)scroll;
    int handle = !plain && i >= FIRST_DASH && st[depth - 1].scr == M_DASHES, right = LX + LW - 18;
    if (handle && i == grab + FIRST_DASH && grab >= 0) {
        y = grab_y - grab_off;
        d_glow(LX, y, LW, ROW_H - 8, ALPHA(CYAN, 60));
        press = i;
    }
    if (y > LTOP - ROW_H && y < LBOT) {
        int vw = value ? gfx_text_w(F_REGULAR, 16, value) : 0;
        if (vw > 420) vw = 420;
        if (!plain) d_card(LX, y, LW, ROW_H - 8, press == i ? CARD2 : CARD, BORDER);
        if (ic >= 0) d_icon(ic, 0, LX + 28, y + 23, SUB);
        d_text(plain ? F_REGULAR : F_MEDIUM, plain ? 15 : 16, LX + (ic >= 0 ? 54 : plain ? 2 : 18),
               y + (plain ? 28 : 29), 0, LW - (handle ? 120 : 80) - vw, plain ? SUB : WHITE, label);
        if (handle) {
            for (int k = 0; k < 3; k++) gfx_fill(right - 20, y + 16 + k * 6, 20, 2, SUB);
            right -= 40;
        }
        if (value) d_text(F_REGULAR, 16, right, y + 29, 2, 420, vc, value);
        if (focus_on && focus == i) d_frame(LX - 2, y - 2, LW + 4, ROW_H - 4, 2, CYAN);
    }
    return act == i && !plain;
}

static int row(int ic, const char *label, const char *value) { return row_(ic, label, value, SUB, 0); }
static void note(const char *s) { row_(-1, s, NULL, SUB, 1); }

/* Loeschen und Aehnliches: erst der zweite Tipp zaehlt. */
static int row_danger(int ic, const char *label)
{
    int hot = armed == idx && mono_now() < armed_until;
    if (!row_(ic, label, hot ? T("Nochmal tippen") : NULL, RED, 0)) return 0;
    if (hot) { armed = -1; return 1; }
    armed = idx - 1;
    armed_until = mono_now() + 4;
    return 0;
}

static const char *conn_text(Color *c)
{
    *c = conn == CONN_OK ? GREEN : conn == CONN_ERROR ? RED : SUB;
    return conn == CONN_OK ? T("Verbunden") : conn == CONN_ERROR ? mod->error :
           conn == CONN_SETUP ? T("Nicht eingerichtet") : T("Verbinde …");
}

/* Zeigt den Ladezustand des Geraetekatalogs; 1 = kann benutzt werden. */
static int catalog_ready(void)
{
    int s = ha_catalog_state();
    if (s == CAT_READY) return 1;
    if (s == CAT_NONE) ha_catalog_request();
    if (s == CAT_FAILED) {
        note(conn == CONN_SETUP ? T("Erst die Verbindung einrichten.") : T("Geräte konnten nicht gelesen werden."));
        if (row(IC_HELP_CIRCLE_OUTLINE, T("Nochmal versuchen"), NULL)) ha_catalog_request();
    } else {
        note(T("Geräte werden gelesen …"));
    }
    return 0;
}

/* Alle Raeume des Katalogs, alphabetisch und ohne Doppelte */
static int cmp_area(const void *a, const void *b) { return strcmp(a, b); }
static int areas(char out[][32], int max)
{
    int n = 0;
    for (int i = 0; i < catalog_n; i++) {
        int j = 0;
        if (!catalog[i].area[0]) continue;
        while (j < n && strcmp(out[j], catalog[i].area)) j++;
        if (j == n && n < max) strcpy(out[n++], catalog[i].area);
    }
    qsort(out, n, 32, cmp_area);
    return n;
}

static int page_named(const char *t)
{
    for (int i = 0; i < dash.n; i++) if (!strcmp(dash.p[i].title, t)) return i;
    return -1;
}

static void lang_row(void)
{
    static const char *const name[LANG_COUNT] = { "Auto", "Deutsch", "English" };
    if (!row(IC_SCRIPT_TEXT, lang_de() ? "Sprache / Language" : "Language / Sprache",
             cfg.lang == LANG_AUTO ? T("Automatisch") : name[cfg.lang])) return;
    cfg.lang = (cfg.lang + 1) % LANG_COUNT;
    lang_set(cfg.lang);
    save_config();
}

static void standby_row(void)
{
    static const int step[] = { 1, 2, 5, 10, 15, 30, 0 };
    size_t i = 0;
    char b[32];
    if (cfg.standby) snprintf(b, sizeof(b), T("nach %d min"), cfg.standby);
    else copy_text(b, sizeof(b), T("Nie"));
    if (!row(IC_POWER, T("Standby im Akkubetrieb"), b)) return;
    while (step[i] && step[i] <= cfg.standby) i++;
    cfg.standby = cfg.standby ? step[i] : step[0];
    save_config();
}

/* ------------------------------------------------------------ Bildschirme */

static void create_all(void)
{
    static char a[64][32];
    char b[64];
    int n = areas(a, 64), made = 0;
    for (int i = 0; i < n; i++)
        if (page_named(a[i]) < 0 && dash_from_area(a[i]) >= 0) made++;
    if (made) changed();
    snprintf(b, sizeof(b), made == 1 ? T("%d Dashboard angelegt") : T("%d Dashboards angelegt"), made);
    ui_say(made ? b : T("Keine neuen Räume gefunden"), made ? GREEN : AMBER);
}

/* Verbunden, aber noch leer: automatisch fuellen oder selbst anfangen. 1 = gewaehlt */
static int first_dash_rows(void)
{
    if (conn != CONN_OK || dash.n) return 0;
    note(T("Verbunden! Wie möchtest du anfangen?"));
    if (row(IC_HOME, T("Dashboards automatisch aus Räumen anlegen"), NULL)) {
        ha_catalog_request();
        want_cat = 1;
        return 1;
    }
    if (row(IC_PLUS, T("Leer anfangen und selbst zusammenstellen"), NULL)) {
        ask(ASK_NEWPAGE, T("Name des Dashboards"), "", 30, TI_TEXT);
        return 1;
    }
    return 0;
}

static void scr_main(void)
{
    Color c;
    char b[32];
    const char *s = conn_text(&c);

    title_ = T("Einstellungen");
    if (row_(IC_WIFI, T("Verbindung zu Home Assistant"), s, c, 0)) { enter(M_CONN); return; }
    snprintf(b, sizeof(b), "%d", dash.n);
    if (row(IC_HOME, "Dashboards", b)) { enter(M_DASHES); return; }
    if (first_dash_rows()) return;
    if (row(IC_HELP_CIRCLE_OUTLINE, T("Geräte neu einlesen"),
            ha_catalog_state() == CAT_LOADING ? T("Läuft …") : NULL)) { ha_catalog_request(); want_cat = 2; return; }
    lang_row();
    standby_row();
    note(T("Wischen oder L / R: Dashboard wechseln     START: Einstellungen     X: schalten"));
    note(T("Rollos und Heizung mit Tasten: Dreieck auf/wärmer, Quadrat zu/kälter"));
    note("VitaHome 1.3.5");
}

static void scr_conn(void)
{
    Color c;
    char b[48];
    const char *s = conn_text(&c);

    title_ = cfg_exists ? T("Verbindung") : T("Willkommen – Verbindung einrichten");
    if (row(IC_HOME, T("Adresse"), cfg.host[0] ? cfg.host : T("z. B. 192.168.1.10:8123"))) {
        ask(ASK_HOST, T("IP-Adresse von Home Assistant"), cfg.host, 150, TI_URL);
        return;
    }
    if (cfg.token[0]) snprintf(b, sizeof(b), T("Gesetzt (%d Zeichen)"), (int)strlen(cfg.token));
    else strcpy(b, T("Fehlt"));
    if (row(IC_LOCK, T("Zugriffstoken eintippen"), b)) {
        ask(ASK_TOKEN, T("Langlebiges Zugriffstoken"), "", 500, TI_TEXT);
        return;
    }
    if (row(IC_DESKTOP_CLASSIC, T("Bequemer: am Handy oder Computer eingeben"), NULL)) {
        if (web_start(&cfg)) ui_say(T("Webseite konnte nicht gestartet werden"), RED);
        else enter(M_WEB);
        return;
    }
    snprintf(b, sizeof(b), T("alle %d Sekunden"), cfg.poll);
    if (row(IC_GAUGE, T("Aktualisieren"), b)) {
        cfg.poll = cfg.poll < 2 ? 2 : cfg.poll < 3 ? 3 : cfg.poll < 5 ? 5 : cfg.poll < 10 ? 10 :
                   cfg.poll < 30 ? 30 : 1;
        save_config();
        return;
    }
    row_(IC_WIFI, "Status", s, c, 0);
    if (first_dash_rows()) return;
    if (!cfg_exists) lang_row();
    if (conn != CONN_OK) note(T("Token erstellen: in Home Assistant auf Profil, Sicherheit, Langlebige Zugriffstoken."));
}

static void scr_web(void)
{
    char ip[32], b[80];
    Config c;

    title_ = T("Am Handy oder Computer eingeben");
    if (plat_ip(ip, sizeof(ip))) strcpy(ip, "?");
    snprintf(b, sizeof(b), "http://%s:%d", ip, WEB_PORT);
    d_card(130, 130, 700, 300, CARD, BORDER);
    d_text(F_REGULAR, 16, 480, 176, 1, 660, SUB, T("Im selben WLAN diese Seite im Browser öffnen:"));
    d_text(F_BOLD, 26, 480, 218, 1, 660, WHITE, b);
    d_text(F_REGULAR, 16, 480, 276, 1, 660, SUB, T("und dort diesen Code eingeben:"));
    d_text(F_BOLD, 31, 480, 324, 1, 660, AMBER, web_code());
    d_text(F_REGULAR, 14, 480, 396, 1, 660, SUB,
           T("Die Übertragung ist unverschlüsselt – nur im eigenen WLAN benutzen."));
    if (web_poll(&c)) {
        cfg = c;
        save_config();
        ui_say(T("Zugangsdaten empfangen"), GREEN);
        back();
    }
}

static void scr_dashes(void)
{
    title_ = "Dashboards";
    if (row(IC_PLUS, T("Neues Dashboard aus einem Raum"), NULL)) { enter(M_AREAS); return; }
    if (row(IC_PLUS, T("Neues leeres Dashboard"), NULL)) {
        ask(ASK_NEWPAGE, T("Name des Dashboards"), "", 30, TI_TEXT);
        return;
    }
    for (int k = 0; k < dash.n; k++) {
        /* Die gezogene Zeile zuletzt, damit sie obenauf liegt. */
        int i = grab < 0 ? k : k == dash.n - 1 ? grab : k < grab ? k : k + 1, n = 0;
        char b[32];
        idx = FIRST_DASH + i;
        for (int g = 0; g < dash.p[i].n; g++) n += dash.p[i].g[g].n;
        snprintf(b, sizeof(b), T("%d Kacheln"), n);
        if (row(dash.p[i].icon, dash.p[i].title, b)) { pg = i; enter(M_DASH); return; }
    }
    idx = FIRST_DASH + dash.n;
    if (dash.n) note(T("Löschen: Zeile lange drücken.     Reihenfolge ändern: rechts am Griff ziehen."));
}

static void scr_delete(void)
{
    snprintf(title_buf, sizeof(title_buf), T("%s löschen?"), dash.p[pg].title);
    title_ = title_buf;
    note(T("Gelöscht wird nur die Ansicht auf der Vita. In Home Assistant ändert sich nichts."));
    if (row(IC_MINUS, T("Ja, löschen"), NULL)) { dash_remove_page(pg); changed(); back(); return; }
    if (row(IC_CHEVRON_LEFT, T("Abbrechen"), NULL)) back();
}

static void scr_areas(void)
{
    static char a[64][32];
    int n;
    title_ = T("Raum wählen");
    if (!catalog_ready()) return;
    n = areas(a, 64);
    if (n > 1 && row(IC_HOME, T("Alle fehlenden Räume"), NULL)) { create_all(); back(); return; }
    for (int i = 0; i < n; i++)
        if (row(icon_for_area(a[i]), a[i], page_named(a[i]) >= 0 ? T("Gibt es schon") : NULL)) {
            int p = dash_from_area(a[i]);
            if (p < 0) { ui_say(T("In diesem Raum gibt es nichts Passendes"), AMBER); return; }
            changed();
            pg = p;
            back();
            enter(M_DASH);
            return;
        }
    if (!n) note(T("In Home Assistant sind noch keine Geräte einem Raum zugeordnet."));
}

static void scr_dash(void)
{
    Page *p = &dash.p[pg];
    char b[32];

    title_ = p->title;
    if (row(IC_LIGHTBULB, T("Geräte auswählen"), NULL)) { enter(M_PICK_AREA); return; }
    if (row(IC_HOME, T("Kacheln bearbeiten"), NULL)) { enter(M_TILES); return; }
    if (row(IC_SCRIPT_TEXT, T("Umbenennen"), NULL)) { ask(ASK_PAGE, T("Name des Dashboards"), p->title, 30, TI_TEXT); return; }
    if (row(p->icon, T("Symbol"), NULL)) { icon_for_tile = 0; enter(M_ICON); return; }
    snprintf(b, sizeof(b), T("Platz %d von %d"), pg + 1, dash.n);
    if (row(IC_CHEVRON_LEFT, T("Weiter nach vorn"), b)) { pg = dash_move_page(pg, -1); changed(); return; }
    if (row(IC_CHEVRON_RIGHT, T("Weiter nach hinten"), b)) { pg = dash_move_page(pg, 1); changed(); return; }
    if (row_danger(IC_MINUS, T("Dashboard löschen"))) { dash_remove_page(pg); changed(); back(); }
}

static void scr_icon(void)
{
    short *ic = icon_for_tile ? &dash.p[pg].g[tg].t[tt].icon : &dash.p[pg].icon;
    title_ = T("Symbol wählen");
    if (icon_for_tile && row(IC_HELP_CIRCLE_OUTLINE, T("Automatisch"), *ic < 0 ? T("Gewählt") : NULL)) {
        *ic = -1; changed(); back(); return;
    }
    for (int i = 0; i < IC_CHOICES; i++)
        if (row(i, icon_names[i], *ic == i ? T("Gewählt") : NULL)) { *ic = (short)i; changed(); back(); return; }
}

static void scr_pick_area(void)
{
    static char a[64][32];
    int n;
    title_ = T("Geräte aus …");
    if (!catalog_ready()) return;
    n = areas(a, 64);
    for (int i = 0; i < n; i++)         /* der passende Raum zuerst */
        if (!strcmp(a[i], dash.p[pg].title) && row(icon_for_area(a[i]), a[i], T("Dieser Raum"))) {
            strcpy(area, a[i]); enter(M_PICK); return;
        }
    if (row(IC_HOME, T("Ohne Raum"), NULL)) { area[0] = 0; enter(M_PICK); return; }
    for (int i = 0; i < n; i++)
        if (strcmp(a[i], dash.p[pg].title) && row(icon_for_area(a[i]), a[i], NULL)) {
            strcpy(area, a[i]); enter(M_PICK); return;
        }
}

static void scr_pick(void)
{
    title_ = area[0] ? area : T("Ohne Raum");
    if (!catalog_ready()) return;
    for (int i = 0; i < catalog_n; i++) {
        CatItem *c = &catalog[i];
        int in;
        if (strcmp(c->area, area)) continue;
        /* Nur sichtbare Zeilen kosten Arbeit - der Katalog ist lang. */
        if (idx != act && (LTOP + idx * ROW_H - scroll < LTOP - ROW_H || LTOP + idx * ROW_H - scroll > LBOT)) { idx++; continue; }
        in = dash_find(&dash.p[pg], c->id) != NULL;
        if (row_(icon_for_device(c->id, c->dclass, 0), c->name[0] ? c->name : c->id,
                 in ? T("Auf dem Dashboard") : c->id, in ? GREEN : FAINT, 0)) {
            if (in) dash_remove_device(&dash.p[pg], c->id);
            else if (dash_add_device(&dash.p[pg], c)) { ui_say(T("Auf diesem Dashboard ist kein Platz mehr"), AMBER); return; }
            changed();
            return;
        }
    }
}

static const char *const size_text[] = { "Klein", "Breit", "Hoch", "Groß" };

static const char *label_of(const Tile *t)
{
    if (!strcmp(t->id, ID_ALLOFF) && !t->name[0]) return T("Alle aus");
    if (t->name[0]) return t->name;
    for (int i = 0; i < mod->n; i++)
        if (!strcmp(mod->e[i].id, t->id) && mod->e[i].name[0]) return mod->e[i].name;
    return t->id;
}

static void scr_tiles(void)
{
    Page *p = &dash.p[pg];
    title_ = T("Kacheln bearbeiten");
    if (!p->n) note(T("Noch leer – zuerst Geräte auswählen."));
    for (int g = 0; g < p->n; g++)
        for (int k = 0; k < p->g[g].n; k++) {
            Tile *t = &p->g[g].t[k];
            if (row(t->icon >= 0 ? t->icon : icon_for_device(t->id, "", 0), label_of(t), dash_group_title(&p->g[g]))) {
                tg = g; tt = k; enter(M_TILE); return;
            }
        }
}

static void scr_tile(void)
{
    Page *p = &dash.p[pg];
    Tile *t = &p->g[tg].t[tt];
    int cf = t->flags & (TF_CONFIRM | TF_CONFIRM_OFF);

    copy_text(title_buf, sizeof(title_buf), label_of(t));
    title_ = title_buf;
    if (row(IC_SCRIPT_TEXT, "Name", t->name[0] ? t->name : T("Wie in Home Assistant"))) {
        ask(ASK_TILE, T("Name (leer = wie in Home Assistant)"), t->name, 38, TI_TEXT); return;
    }
    if (row(t->icon >= 0 ? t->icon : icon_for_device(t->id, "", 0), T("Symbol"), t->icon >= 0 ? NULL : T("Automatisch"))) {
        icon_for_tile = 1; enter(M_ICON); return;
    }
    if (row(IC_HOME, T("Größe"), T(size_text[t->size]))) { t->size = (t->size + 1) % SZ_COUNT; changed(); return; }
    if (in_domain(t->id, "sensor")) { if (gauge_rows(t)) return; goto order; }
    if (row(IC_LOCK, T("Vor dem Schalten nachfragen"),
            cf & TF_CONFIRM ? T("Immer") : cf ? T("Nur beim Ausschalten") : T("Nein"))) {
        t->flags &= ~(TF_CONFIRM | TF_CONFIRM_OFF);
        t->flags |= !cf ? TF_CONFIRM_OFF : cf & TF_CONFIRM ? 0 : TF_CONFIRM;
        changed(); return;
    }
    if (row(IC_EYE, T("Nur anzeigen, nicht schalten"), t->flags & TF_READONLY ? T("Ja") : T("Nein"))) {
        t->flags ^= TF_READONLY; changed(); return;
    }
    if (row(IC_GAUGE, T("Braucht lange zum Schalten"), t->flags & TF_SLOW ? T("Ja") : T("Nein"))) {
        t->flags ^= TF_SLOW; changed(); return;
    }
    if (row(IC_CHECK, T("Eingang: nur einer der Gruppe ist aktiv"), t->flags & TF_ONLY_ON ? T("Ja") : T("Nein"))) {
        t->flags ^= TF_ONLY_ON; changed(); return;
    }
order:
    if (row(IC_CHEVRON_LEFT, T("Weiter nach vorn"), NULL)) { dash_move_tile(p, &tg, &tt, -1); changed(); return; }
    if (row(IC_CHEVRON_RIGHT, T("Weiter nach hinten"), NULL)) { dash_move_tile(p, &tg, &tt, 1); changed(); return; }
    if (row(IC_SCRIPT_TEXT, T("Überschrift der Gruppe"), dash_group_title(&p->g[tg]))) {
        ask(ASK_GROUP, T("Überschrift der Gruppe"), p->g[tg].title, 30, TI_TEXT); return;
    }
    if (row_danger(IC_MINUS, T("Vom Dashboard entfernen"))) { dash_remove_tile(p, tg, tt); changed(); back(); }
}

/* --------------------------------------------------------------- Rahmen */

static void clamp_scroll(void)
{
    float max = count * ROW_H - (LBOT - LTOP);
    if (scroll > max) scroll = max;
    if (scroll < 0) scroll = 0;
}

void menu_draw(const Model *m)
{
    static void (*const fn[])(void) = { scr_main, scr_conn, scr_web, scr_dashes, scr_dash,
        scr_areas, scr_icon, scr_pick_area, scr_pick, scr_tiles, scr_tile, scr_delete };
    char b[600];
    int r;

    mod = m;
    conn = m->conn;
    if (asking && (r = text_input_poll(b, sizeof(b)))) {
        if (r > 0) answered(b);
        asking = ASK_NONE;
    }
    if (want_cat && ha_catalog_state() != CAT_LOADING) {
        if (ha_catalog_state() == CAT_FAILED) ui_say(T("Geräte konnten nicht gelesen werden"), RED);
        else if (want_cat == 1) create_all();
        else {
            snprintf(b, sizeof(b), T("%d Geräte gelesen"), catalog_n);
            ui_say(b, GREEN);
        }
        want_cat = 0;
    }

    idx = 0;
    title_ = "";
    r = depth;
    fn[st[depth - 1].scr]();
    act = -1;
    if (!active_) { gfx_fill(0, 0, SCREEN_W, SCREEN_H, BG); return; }
    if (r == depth) { count = idx; clamp_scroll(); }
    if (focus >= count) focus = count ? count - 1 : 0;

    gfx_fill(0, 0, SCREEN_W, 84, HEAD);
    gfx_fill(0, 84, SCREEN_W, 1, BORDER);
    d_icon(IC_CHEVRON_LEFT, 2, 38, 43, WHITE);
    d_text(F_BOLD, 22, 72, 51, 0, 780, WHITE, title_);
    if (count * ROW_H > LBOT - LTOP) {
        int h = LBOT - LTOP, bar = h * h / (count * ROW_H);
        if (bar < 30) bar = 30;
        gfx_fill(914, LTOP + (int)((h - bar) * scroll / (count * ROW_H - h)), 4, bar, CARD2);
    }
}

static int row_at(int y)
{
    int i = (int)((y - LTOP + scroll) / ROW_H);
    return y < LTOP || i < 0 || i >= count ? -1 : i;
}

/* Gezogene Zeile folgt dem Finger, die anderen ruecken nach. */
static void drag_dash(int y)
{
    int to;
    grab_y = y;
    if (y > LBOT - 50) scroll += 6;
    if (y < LTOP + 40) scroll -= 6;
    clamp_scroll();
    to = (int)((y - grab_off + ROW_H / 2 - LTOP + scroll) / ROW_H) - FIRST_DASH;
    if (to < 0) to = 0;
    if (to > dash.n - 1) to = dash.n - 1;
    while (grab < to) grab = dash_move_page(grab, 1);
    while (grab > to) grab = dash_move_page(grab, -1);
}

void menu_pointer(int x, int y, int down)
{
    static double since;
    static int was, sy, sx, drag;
    static float start, speed;
    static int ly;

    if (asking) { was = 0; grab = -1; return; }
    if (down && !was) since = mono_now();
    if (down && grab < 0 && st[depth - 1].scr == M_DASHES) {
        int r = row_at(was ? sy : y) - FIRST_DASH, rx = was ? sx : x;
        if (r >= 0 && r < dash.n && rx >= LX && rx < LX + LW &&
            ((!was && rx > LX + LW - 64) || (was && !drag && mono_now() - since > .45))) {
            grab = r;
            hold = was;
            hold_y = y;
            grab_off = y - (LTOP + (r + FIRST_DASH) * ROW_H - (int)scroll);
            armed = -1;
        }
    }
    if (grab >= 0) {
        if (down && hold && abs(y - hold_y) <= 16) grab_y = y;
        else if (down) { hold = 0; drag_dash(y); }
        else {
            int del = hold ? grab : -1;
            grab = press = -1;
            hold = 0;
            speed = 0;
            if (del >= 0) { pg = del; enter(M_DELETE); }
            else changed();
        }
        drag = 1;
        focus_on = 0;
        was = down;
        return;
    }
    if (down && !was) { sx = x; sy = ly = y; start = scroll; drag = 0; speed = 0; focus_on = 0; }
    if (down) {
        if (abs(y - sy) > 16) drag = 1;
        if (drag) { scroll = start - (y - sy); speed = ly - y; clamp_scroll(); }
        press = drag ? -1 : row_at(y);
        ly = y;
    } else {
        press = -1;
        if (was && !drag) {
            if (sy < 84) { if (sx < 400) back(); }
            else if (sx >= LX && sx < LX + LW && (act = row_at(sy)) >= 0) focus = act;
        } else if (drag && (speed > .5f || speed < -.5f)) {
            scroll += speed;
            speed *= .94f;
            clamp_scroll();
        }
    }
    was = down;
}

void menu_key(int k)
{
    int step = k == K_PREV || k == K_NEXT ? 7 : 1, y;

    if (asking || grab >= 0) return;
    if (k == K_BACK) { back(); return; }
    if (k == K_MENU) { while (active_) back(); return; }
    if (!focus_on) { focus_on = 1; }
    else if (k == K_OK) { act = focus; return; }
    else if (k == K_UP || k == K_PREV) focus -= step;
    else if (k == K_DOWN || k == K_NEXT) focus += step;
    if (focus >= count) focus = count - 1;
    if (focus < 0) focus = 0;
    y = focus * ROW_H;
    if (y < scroll) scroll = y;
    if (y + ROW_H > scroll + LBOT - LTOP) scroll = y + ROW_H - (LBOT - LTOP);
    clamp_scroll();
}
