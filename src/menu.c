/* Einstellungen. Jeder Bildschirm ist eine Funktion, die ihre Zeilen jedes Bild
 * neu aufruft; row() zeichnet die Zeile und meldet, ob sie gewaehlt wurde.
 * Wer dabei Daten aendert, kehrt sofort zurueck - das naechste Bild stimmt. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dash.h"
#include "draw.h"
#include "platform.h"
#include "ui.h"
#include "util.h"
#include "websetup.h"

#define LX     60
#define LW     840
#define LTOP   98
#define LBOT   536
#define ROW_H  54

enum { M_MAIN, M_CONN, M_WEB, M_DASHES, M_DASH, M_AREAS, M_ICON, M_PICK_AREA, M_PICK,
       M_TILES, M_TILE };

static char cfg_path[128], dash_path[128];
static Config cfg;
static int cfg_exists;

static struct { int scr, focus; float scroll; } st[12];
static int depth, active_;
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
static int want_cat;                 /* 1 = alle Raeume anlegen, sobald gelesen */

enum { ASK_NONE, ASK_HOST, ASK_TOKEN, ASK_PAGE, ASK_NEWPAGE, ASK_TILE, ASK_GROUP };
static int asking;

void menu_init(const char *c, const char *d)
{
    copy_text(cfg_path, sizeof(cfg_path), c);
    copy_text(dash_path, sizeof(dash_path), d);
    cfg_exists = !config_load(cfg_path, &cfg) && cfg.host[0] && cfg.token[0];
    ha_configure(&cfg);
}

int menu_active(void) { return active_; }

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
        if (dash_save(dash_path)) ui_say("Dashboards konnten nicht gespeichert werden", RED);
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
    if (text_input_open(title, initial, max, type)) ui_say("Tastatur ließ sich nicht öffnen", RED);
    else asking = what;
}

static void save_config(void)
{
    if (config_save(cfg_path, &cfg)) ui_say("Einstellungen konnten nicht gespeichert werden", RED);
    cfg_exists = cfg.host[0] && cfg.token[0];
    ha_configure(&cfg);
}

static void no_spaces(char *s)
{
    char *d = s;
    for (; *s; s++) if ((unsigned char)*s > ' ') *d++ = *s;
    *d = 0;
}

static void answered(const char *s)
{
    char b[600];
    copy_text(b, sizeof(b), s);
    if (asking == ASK_HOST || asking == ASK_TOKEN) {
        no_spaces(b);
        if (asking == ASK_HOST) copy_text(cfg.host, sizeof(cfg.host), b);
        else if (*b) copy_text(cfg.token, sizeof(cfg.token), b);
        save_config();
        return;
    }
    for (char *p = b; *p; p++) if (*p == '|' || *p == '\n' || *p == '\r') *p = ' ';   /* Dateiformat */
    s = trim(b);
    if (asking == ASK_TILE) copy_text(dash.p[pg].g[tg].t[tt].name, 40, s);
    if (!*s && asking != ASK_TILE) return;
    if (asking == ASK_GROUP) copy_text(dash.p[pg].g[tg].title, 32, s);
    if (asking == ASK_PAGE) copy_text(dash.p[pg].title, 32, s);
    if (asking == ASK_NEWPAGE) {
        if (!dash_add_page(s, -1)) { ui_say("Mehr Dashboards gehen nicht", AMBER); return; }
        pg = dash.n - 1;
        enter(M_DASH);
    }
    changed();
}

/* ----------------------------------------------------------------- Zeilen */

static int row_(int ic, const char *label, const char *value, Color vc, int plain)
{
    int i = idx++, y = LTOP + i * ROW_H - (int)scroll;
    if (y > LTOP - ROW_H && y < LBOT) {
        int vw = value ? gfx_text_w(F_REGULAR, 16, value) : 0;
        if (vw > 420) vw = 420;
        if (!plain) d_card(LX, y, LW, ROW_H - 8, press == i ? CARD2 : CARD, BORDER);
        if (ic >= 0) d_icon(ic, 0, LX + 28, y + 23, SUB);
        d_text(plain ? F_REGULAR : F_MEDIUM, plain ? 15 : 16, LX + (ic >= 0 ? 54 : plain ? 2 : 18),
               y + (plain ? 28 : 29), 0, LW - 80 - vw, plain ? SUB : WHITE, label);
        if (value) d_text(F_REGULAR, 16, LX + LW - 18, y + 29, 2, 420, vc, value);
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
    if (!row_(ic, label, hot ? "Nochmal tippen" : NULL, RED, 0)) return 0;
    if (hot) { armed = -1; return 1; }
    armed = idx - 1;
    armed_until = mono_now() + 4;
    return 0;
}

static const char *conn_text(Color *c)
{
    *c = conn == CONN_OK ? GREEN : conn == CONN_ERROR ? RED : SUB;
    return conn == CONN_OK ? "Verbunden" : conn == CONN_ERROR ? mod->error :
           conn == CONN_SETUP ? "Nicht eingerichtet" : "Verbinde …";
}

/* Zeigt den Ladezustand des Geraetekatalogs; 1 = kann benutzt werden. */
static int catalog_ready(void)
{
    int s = ha_catalog_state();
    if (s == CAT_READY) return 1;
    if (s == CAT_NONE) ha_catalog_request();
    if (s == CAT_FAILED) {
        note(conn == CONN_SETUP ? "Erst die Verbindung einrichten." : "Geräte konnten nicht gelesen werden.");
        if (row(IC_HELP_CIRCLE_OUTLINE, "Nochmal versuchen", NULL)) ha_catalog_request();
    } else {
        note("Geräte werden gelesen …");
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

/* ------------------------------------------------------------ Bildschirme */

static void create_all(void)
{
    static char a[64][32];
    char b[64];
    int n = areas(a, 64), made = 0;
    for (int i = 0; i < n; i++)
        if (page_named(a[i]) < 0 && dash_from_area(a[i]) >= 0) made++;
    if (made) changed();
    snprintf(b, sizeof(b), made == 1 ? "%d Dashboard angelegt" : "%d Dashboards angelegt", made);
    ui_say(made ? b : "Keine neuen Räume gefunden", made ? GREEN : AMBER);
}

static void scr_main(void)
{
    Color c;
    char b[32];
    const char *s = conn_text(&c);

    title_ = "Einstellungen";
    if (row_(IC_WIFI, "Verbindung zu Home Assistant", s, c, 0)) { enter(M_CONN); return; }
    snprintf(b, sizeof(b), "%d", dash.n);
    if (row(IC_HOME, "Dashboards", b)) { enter(M_DASHES); return; }
    if (conn == CONN_OK && !dash.n) {
        if (row(IC_PLUS, "Für jeden Raum ein Dashboard anlegen", NULL)) { ha_catalog_request(); want_cat = 1; return; }
    }
    if (row(IC_HELP_CIRCLE_OUTLINE, "Geräte neu einlesen",
            ha_catalog_state() == CAT_LOADING ? "Läuft …" : NULL)) { ha_catalog_request(); want_cat = 2; return; }
    note("Wischen oder L / R: Dashboard wechseln     START: Einstellungen     X: schalten");
    note("Rollos und Heizung mit Tasten: Dreieck auf/wärmer, Quadrat zu/kälter");
    note("VitaHome 1.1.1");
}

static void scr_conn(void)
{
    Color c;
    char b[48];
    const char *s = conn_text(&c);

    title_ = cfg_exists ? "Verbindung" : "Willkommen – Verbindung einrichten";
    if (row(IC_HOME, "Adresse", cfg.host[0] ? cfg.host : "z. B. 192.168.1.10:8123")) {
        ask(ASK_HOST, "Adresse von Home Assistant", cfg.host, 150, TI_URL);
        return;
    }
    if (cfg.token[0]) snprintf(b, sizeof(b), "Gesetzt (%d Zeichen)", (int)strlen(cfg.token));
    else strcpy(b, "Fehlt");
    if (row(IC_LOCK, "Zugriffstoken eintippen", b)) {
        ask(ASK_TOKEN, "Langlebiges Zugriffstoken", "", 500, TI_TEXT);
        return;
    }
    if (row(IC_DESKTOP_CLASSIC, "Bequemer: am Handy oder Computer eingeben", NULL)) {
        if (web_start(&cfg)) ui_say("Webseite konnte nicht gestartet werden", RED);
        else enter(M_WEB);
        return;
    }
    snprintf(b, sizeof(b), "alle %d Sekunden", cfg.poll);
    if (row(IC_GAUGE, "Aktualisieren", b)) {
        cfg.poll = cfg.poll < 2 ? 2 : cfg.poll < 3 ? 3 : cfg.poll < 5 ? 5 : cfg.poll < 10 ? 10 :
                   cfg.poll < 30 ? 30 : 1;
        save_config();
        return;
    }
    row_(IC_WIFI, "Status", s, c, 0);
    if (conn == CONN_OK && !dash.n &&
        row(IC_PLUS, "Weiter: für jeden Raum ein Dashboard anlegen", NULL)) {
        ha_catalog_request();
        want_cat = 1;
        return;
    }
    note("Token erstellen: in Home Assistant auf Profil, Sicherheit, Langlebige Zugriffstoken.");
}

static void scr_web(void)
{
    char ip[32], b[80];
    Config c;

    title_ = "Am Handy oder Computer eingeben";
    if (plat_ip(ip, sizeof(ip))) strcpy(ip, "?");
    snprintf(b, sizeof(b), "http://%s:%d", ip, WEB_PORT);
    d_card(130, 130, 700, 300, CARD, BORDER);
    d_text(F_REGULAR, 16, 480, 176, 1, 660, SUB, "Im selben WLAN diese Seite im Browser öffnen:");
    d_text(F_BOLD, 26, 480, 218, 1, 660, WHITE, b);
    d_text(F_REGULAR, 16, 480, 276, 1, 660, SUB, "und dort diesen Code eingeben:");
    d_text(F_BOLD, 31, 480, 324, 1, 660, AMBER, web_code());
    d_text(F_REGULAR, 14, 480, 396, 1, 660, SUB,
           "Die Übertragung ist unverschlüsselt – nur im eigenen WLAN benutzen.");
    if (web_poll(&c)) {
        cfg = c;
        save_config();
        ui_say("Zugangsdaten empfangen", GREEN);
        back();
    }
}

static void scr_dashes(void)
{
    title_ = "Dashboards";
    if (row(IC_PLUS, "Neues Dashboard aus einem Raum", NULL)) { enter(M_AREAS); return; }
    if (row(IC_PLUS, "Neues leeres Dashboard", NULL)) {
        ask(ASK_NEWPAGE, "Name des Dashboards", "", 30, TI_TEXT);
        return;
    }
    for (int i = 0; i < dash.n; i++) {
        int n = 0;
        char b[32];
        for (int g = 0; g < dash.p[i].n; g++) n += dash.p[i].g[g].n;
        snprintf(b, sizeof(b), "%d Kacheln", n);
        if (row(dash.p[i].icon, dash.p[i].title, b)) { pg = i; enter(M_DASH); return; }
    }
}

static void scr_areas(void)
{
    static char a[64][32];
    int n;
    title_ = "Raum wählen";
    if (!catalog_ready()) return;
    n = areas(a, 64);
    if (n > 1 && row(IC_HOME, "Alle fehlenden Räume", NULL)) { create_all(); back(); return; }
    for (int i = 0; i < n; i++)
        if (row(icon_for_area(a[i]), a[i], page_named(a[i]) >= 0 ? "Gibt es schon" : NULL)) {
            int p = dash_from_area(a[i]);
            if (p < 0) { ui_say("In diesem Raum gibt es nichts Passendes", AMBER); return; }
            changed();
            pg = p;
            back();
            enter(M_DASH);
            return;
        }
    if (!n) note("In Home Assistant sind noch keine Geräte einem Raum zugeordnet.");
}

static void scr_dash(void)
{
    Page *p = &dash.p[pg];
    char b[32];

    title_ = p->title;
    if (row(IC_LIGHTBULB, "Geräte auswählen", NULL)) { enter(M_PICK_AREA); return; }
    if (row(IC_HOME, "Kacheln bearbeiten", NULL)) { enter(M_TILES); return; }
    if (row(IC_SCRIPT_TEXT, "Umbenennen", NULL)) { ask(ASK_PAGE, "Name des Dashboards", p->title, 30, TI_TEXT); return; }
    if (row(p->icon, "Symbol", NULL)) { icon_for_tile = 0; enter(M_ICON); return; }
    snprintf(b, sizeof(b), "Platz %d von %d", pg + 1, dash.n);
    if (row(IC_CHEVRON_LEFT, "Weiter nach vorn", b)) { pg = dash_move_page(pg, -1); changed(); return; }
    if (row(IC_CHEVRON_RIGHT, "Weiter nach hinten", b)) { pg = dash_move_page(pg, 1); changed(); return; }
    if (row_danger(IC_MINUS, "Dashboard löschen")) { dash_remove_page(pg); changed(); back(); }
}

static void scr_icon(void)
{
    short *ic = icon_for_tile ? &dash.p[pg].g[tg].t[tt].icon : &dash.p[pg].icon;
    title_ = "Symbol wählen";
    if (icon_for_tile && row(IC_HELP_CIRCLE_OUTLINE, "Automatisch", *ic < 0 ? "Gewählt" : NULL)) {
        *ic = -1; changed(); back(); return;
    }
    for (int i = 0; i < IC_CHOICES; i++)
        if (row(i, icon_names[i], *ic == i ? "Gewählt" : NULL)) { *ic = (short)i; changed(); back(); return; }
}

static void scr_pick_area(void)
{
    static char a[64][32];
    int n;
    title_ = "Geräte aus …";
    if (!catalog_ready()) return;
    n = areas(a, 64);
    for (int i = 0; i < n; i++)         /* der passende Raum zuerst */
        if (!strcmp(a[i], dash.p[pg].title) && row(icon_for_area(a[i]), a[i], "Dieser Raum")) {
            strcpy(area, a[i]); enter(M_PICK); return;
        }
    if (row(IC_HOME, "Ohne Raum", NULL)) { area[0] = 0; enter(M_PICK); return; }
    for (int i = 0; i < n; i++)
        if (strcmp(a[i], dash.p[pg].title) && row(icon_for_area(a[i]), a[i], NULL)) {
            strcpy(area, a[i]); enter(M_PICK); return;
        }
}

static void scr_pick(void)
{
    title_ = area[0] ? area : "Ohne Raum";
    if (!catalog_ready()) return;
    for (int i = 0; i < catalog_n; i++) {
        CatItem *c = &catalog[i];
        int in;
        if (strcmp(c->area, area)) continue;
        /* Nur sichtbare Zeilen kosten Arbeit - der Katalog ist lang. */
        if (idx != act && (LTOP + idx * ROW_H - scroll < LTOP - ROW_H || LTOP + idx * ROW_H - scroll > LBOT)) { idx++; continue; }
        in = dash_find(&dash.p[pg], c->id) != NULL;
        if (row_(icon_for_device(c->id, c->dclass, 0), c->name[0] ? c->name : c->id,
                 in ? "Auf dem Dashboard" : c->id, in ? GREEN : FAINT, 0)) {
            if (in) dash_remove_device(&dash.p[pg], c->id);
            else if (dash_add_device(&dash.p[pg], c)) { ui_say("Auf diesem Dashboard ist kein Platz mehr", AMBER); return; }
            changed();
            return;
        }
    }
}

static const char *const size_text[] = { "Klein", "Breit", "Hoch", "Groß" };

static const char *label_of(const Tile *t)
{
    if (t->name[0]) return t->name;
    for (int i = 0; i < mod->n; i++)
        if (!strcmp(mod->e[i].id, t->id) && mod->e[i].name[0]) return mod->e[i].name;
    return t->id;
}

static void scr_tiles(void)
{
    Page *p = &dash.p[pg];
    title_ = "Kacheln bearbeiten";
    if (!p->n) note("Noch leer – zuerst Geräte auswählen.");
    for (int g = 0; g < p->n; g++)
        for (int k = 0; k < p->g[g].n; k++) {
            Tile *t = &p->g[g].t[k];
            if (row(t->icon >= 0 ? t->icon : icon_for_device(t->id, "", 0), label_of(t), p->g[g].title)) {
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
    if (row(IC_SCRIPT_TEXT, "Name", t->name[0] ? t->name : "Wie in Home Assistant")) {
        ask(ASK_TILE, "Name (leer = wie in Home Assistant)", t->name, 38, TI_TEXT); return;
    }
    if (row(t->icon >= 0 ? t->icon : icon_for_device(t->id, "", 0), "Symbol", t->icon >= 0 ? NULL : "Automatisch")) {
        icon_for_tile = 1; enter(M_ICON); return;
    }
    if (row(IC_HOME, "Größe", size_text[t->size])) { t->size = (t->size + 1) % SZ_COUNT; changed(); return; }
    if (row(IC_LOCK, "Vor dem Schalten nachfragen",
            cf & TF_CONFIRM ? "Immer" : cf ? "Nur beim Ausschalten" : "Nein")) {
        t->flags &= ~(TF_CONFIRM | TF_CONFIRM_OFF);
        t->flags |= !cf ? TF_CONFIRM_OFF : cf & TF_CONFIRM ? 0 : TF_CONFIRM;
        changed(); return;
    }
    if (row(IC_EYE, "Nur anzeigen, nicht schalten", t->flags & TF_READONLY ? "Ja" : "Nein")) {
        t->flags ^= TF_READONLY; changed(); return;
    }
    if (row(IC_GAUGE, "Braucht lange zum Schalten", t->flags & TF_SLOW ? "Ja" : "Nein")) {
        t->flags ^= TF_SLOW; changed(); return;
    }
    if (row(IC_CHEVRON_LEFT, "Weiter nach vorn", NULL)) { dash_move_tile(p, &tg, &tt, -1); changed(); return; }
    if (row(IC_CHEVRON_RIGHT, "Weiter nach hinten", NULL)) { dash_move_tile(p, &tg, &tt, 1); changed(); return; }
    if (row(IC_SCRIPT_TEXT, "Überschrift der Gruppe", p->g[tg].title)) {
        ask(ASK_GROUP, "Überschrift der Gruppe", p->g[tg].title, 30, TI_TEXT); return;
    }
    if (row_danger(IC_MINUS, "Vom Dashboard entfernen")) { dash_remove_tile(p, tg, tt); changed(); back(); }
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
        scr_areas, scr_icon, scr_pick_area, scr_pick, scr_tiles, scr_tile };
    char b[600];
    int r;

    mod = m;
    conn = m->conn;
    if (asking && (r = text_input_poll(b, sizeof(b)))) {
        if (r > 0) answered(b);
        asking = ASK_NONE;
    }
    if (want_cat && ha_catalog_state() != CAT_LOADING) {
        if (ha_catalog_state() == CAT_FAILED) ui_say("Geräte konnten nicht gelesen werden", RED);
        else if (want_cat == 1) create_all();
        else {
            snprintf(b, sizeof(b), "%d Geräte gelesen", catalog_n);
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

void menu_pointer(int x, int y, int down)
{
    static int was, sy, sx, drag;
    static float start, speed;
    static int ly;

    if (asking) { was = 0; return; }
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

    if (asking) return;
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
