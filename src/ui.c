#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "dash.h"
#include "draw.h"
#include "ui.h"
#include "lang.h"
#include "util.h"

#define TOP      134
#define CELL_H   89
#define GAP      10
#define ROW_P    (CELL_H + GAP + 1)
#define HEAD_H   32              /* Platz fuer die Ueberschrift einer gestapelten Gruppe */
#define COLS     4               /* Spalten je Bildschirm, jede 2x4 Zellen */
#define COLGAP   16
#define MAX_SCR  96
#define MAX_ITEMS (MAX_PAGES * MAX_GROUPS * MAX_TILES)

typedef struct { Tile *t; short scr, x, y, w, h; } Item;
typedef struct { short scr, x, y; const char *s; } Head;
static Item items[MAX_ITEMS];
static Head heads[MAX_PAGES * MAX_GROUPS];
static int nitems, nheads, nscr;
static short scr_page[MAX_SCR], scr_first[MAX_SCR + 1];

/* Nach einem Befehl gilt der Zielzustand, bis HA ihn bestaetigt oder die Frist
 * ablaeuft. Sonst springt die Kachel bei der naechsten Abfrage kurz zurueck. */
static struct { int active, want, slow; double until, from; int quiet; } pend[MAX_ENT];
static struct { int active, sent; float v; double at; } temp[MAX_ENT];

static Model cur;
static float pos;                          /* angezeigter Bildschirm, beim Wischen gebrochen */
static int target, shown_vis = -1, dragging;
static int focus = -1, focus_shown, press_item = -1;
static const Tile *confirm_tile;
static double confirm_until, toast_until;
static char toast[96];
static Color toast_col;
static unsigned seen_failed;

void ui_init(void) { draw_init(); }

void ui_say(const char *s, unsigned c)
{
    copy_text(toast, sizeof(toast), s);
    toast_col = c;
    toast_until = mono_now() + 3;
}

/* --------------------------------------------------------------- Layout */

static int ncols_on(int scr, int total)
{
    int scrs = (total + COLS - 1) / COLS, per = scrs ? (total + scrs - 1) / scrs : 1;
    int left = total - scr * per;
    return left < per ? left : per;
}

/* Mehrere Kacheln teilen sich ein Auswahl-Geraet, deshalb nicht ueber pend:
 * bis HA antwortet, gilt die zuletzt getippte als aktiv. */
static const Tile *sel;
static double sel_until;

static void layout_page(int pi)
{
    Page *p = &dash.p[pi];
    static struct { short col, cx, cy; } at[MAX_GROUPS][MAX_TILES];
    short gcol[MAX_GROUPS], gy[MAX_GROUPS], gcols[MAX_GROUPS], grows[MAX_GROUPS];
    int col = 0, total, scrs, per;

    /* Erst Zellen vergeben: in jeder Gruppe an die erste freie Stelle. */
    for (int g = 0; g < p->n; g++) {
        unsigned char used[MAX_TILES + 1][4][2];
        int last = 0, rows = 0;
        memset(used, 0, sizeof(used));
        gcol[g] = (short)col;
        gy[g] = 0;
        for (int k = 0; k < p->g[g].n; k++) {
            int sz = p->g[g].t[k].size, w = sz & 1 ? 2 : 1, h = sz >= SZ_T ? 2 : 1, done = 0;
            for (int c = 0; c <= MAX_TILES && !done; c++)
                for (int y = 0; y + h <= 4 && !done; y++)
                    for (int x = 0; x + w <= 2 && !done; x++) {
                        int free_ = 1;
                        for (int j = 0; j < h; j++)
                            for (int i = 0; i < w; i++) free_ &= !used[c][y + j][x + i];
                        if (!free_) continue;
                        for (int j = 0; j < h; j++)
                            for (int i = 0; i < w; i++) used[c][y + j][x + i] = 1;
                        at[g][k].col = (short)c;
                        at[g][k].cx = (short)x;
                        at[g][k].cy = (short)y;
                        if (c > last) last = c;
                        if (y + h > rows) rows = y + h;
                        done = 1;
                    }
        }
        gcols[g] = (short)(last + 1);
        grows[g] = (short)rows;
        col += last + 1;
    }
    /* Passt nicht alles auf einen Bildschirm: kleine Gruppen untereinander, sofern
     * das einen Bildschirm spart. Die freie vierte Zeile gibt Platz fuer die Ueberschriften. */
    if (col > COLS) {
        short ncol[MAX_GROUPS], ny[MAX_GROUPS];
        int c = 0, rows = 4, heads_ = 0;
        for (int g = 0; g < p->n; g++) {
            if (g && gcols[g] == 1 && gcols[g - 1] == 1 && rows + grows[g] <= 3) {
                heads_++;
                ncol[g] = (short)(c - 1);
                ny[g] = (short)(rows * ROW_P + heads_ * HEAD_H);
                rows += grows[g];
            } else {
                ncol[g] = (short)c;
                ny[g] = 0;
                c += gcols[g];
                rows = grows[g];
                heads_ = 0;
            }
        }
        if ((c + COLS - 1) / COLS < (col + COLS - 1) / COLS) {
            memcpy(gcol, ncol, sizeof(gcol));
            memcpy(gy, ny, sizeof(gy));
            col = c;
        }
    }
    total = col ? col : 1;
    scrs = (total + COLS - 1) / COLS;
    per = (total + scrs - 1) / scrs;
    for (int s = 0; s < scrs && nscr < MAX_SCR; s++, nscr++) {
        int n = ncols_on(s, total), cw = (920 - COLGAP * (n - 1)) / n, x0, sw;
        if (cw > 340) cw = 340;
        x0 = (SCREEN_W - (cw * n + COLGAP * (n - 1))) / 2;
        sw = (cw - GAP) / 2;
        scr_page[nscr] = (short)pi;
        scr_first[nscr] = (short)nitems;
        for (int g = 0; g < p->n; g++) {
            if (gcol[g] >= s * per && gcol[g] < s * per + n) {
                Head *h = &heads[nheads++];
                h->scr = (short)nscr;
                h->x = (short)(x0 + (gcol[g] - s * per) * (cw + COLGAP));
                h->y = (short)(TOP - 15 + gy[g]);
                h->s = dash_group_title(&p->g[g]);
            }
            for (int k = 0; k < p->g[g].n; k++) {
                int c = gcol[g] + at[g][k].col - s * per, sz = p->g[g].t[k].size;
                Item *it;
                if (c < 0 || c >= n) continue;
                it = &items[nitems++];
                it->t = &p->g[g].t[k];
                it->scr = (short)nscr;
                it->x = (short)(x0 + c * (cw + COLGAP) + at[g][k].cx * (sw + GAP));
                it->y = (short)(TOP + gy[g] + at[g][k].cy * ROW_P);
                it->w = (short)(sz & 1 ? cw : sw);
                it->h = (short)(sz >= SZ_T ? CELL_H * 2 + GAP + 1 : CELL_H);
            }
        }
    }
}

void ui_reload(void)
{
    int page = ui_page();
    nitems = nheads = nscr = 0;
    dash_bind();
    memset(pend, 0, sizeof(pend));
    memset(temp, 0, sizeof(temp));
    confirm_tile = NULL;
    sel = NULL;
    for (int i = 0; i < dash.n; i++) layout_page(i);
    scr_first[nscr] = (short)nitems;
    shown_vis = -1;
    focus = -1;
    press_item = -1;
    ui_goto_page(page);
}

int ui_screens(void) { return nscr; }
int ui_page(void) { return nscr && target < nscr ? scr_page[target] : 0; }

static void go(int s)
{
    if (s < 0 || s >= nscr || s == target) return;
    target = s;
    focus = -1;
    confirm_tile = NULL;
}

void ui_goto_page(int page)
{
    int s = 0;
    while (s < nscr - 1 && scr_page[s] < page) s++;
    target = s;
    pos = s;
}

static void update_visible(void)
{
    int idx[MAX_ENT], n = 0;
    Page *p;

    if (!nscr || shown_vis == scr_page[target]) return;
    shown_vis = scr_page[target];
    p = &dash.p[shown_vis];
    for (int g = 0; g < p->n; g++)
        for (int k = 0; k < p->g[g].n; k++) {
            const int both[] = { p->g[g].t[k].ent, p->g[g].t[k].sent };
            for (int j = 0; j < 2; j++) {
                int e = both[j], dup = 0;
                for (int i = 0; i < n; i++) dup |= idx[i] == e;
                if (e >= 0 && !dup) idx[n++] = e;
            }
        }
    ha_set_visible(idx, n);
}

/* ---------------------------------------------------------- Zustaende */

static const Entity *ent(const Tile *t) { return t->ent >= 0 && t->ent < cur.n ? &cur.e[t->ent] : NULL; }
static int is(const Tile *t, const char *domain) { return in_domain(t->id, domain); }

static int available(const Tile *t)
{
    const Entity *e = ent(t);
    if (!strcmp(t->id, ID_ALLOFF)) return 1;
    if (!e || !e->state[0] || !strcmp(e->state, "unavailable")) return 0;
    /* Nie benutzte Szenen und Taster stehen auf "unknown" und gehen trotzdem. */
    return strcmp(e->state, "unknown") || is(t, "scene") || is(t, "button") || is(t, "input_button");
}

static int opt_on(const Tile *t)
{
    int e = t->sid[0] ? t->sent : t->ent;
    return e >= 0 && e < cur.n && !strcmp(cur.e[e].state, t->sid[0] ? t->sopt : t->opt);
}

static int raw_on(const Tile *t)
{
    const char *s = ent(t) ? ent(t)->state : "";
    if (is(t, "cover")) return strcmp(s, "closed") != 0;
    if (is(t, "lock")) return !strcmp(s, "unlocked") || !strcmp(s, "open");
    if (is(t, "media_player")) return strcmp(s, "off") && strcmp(s, "standby");
    if (is(t, "climate")) return strcmp(s, "off") != 0;
    return !strcmp(s, "on");
}

static int is_on(const Tile *t)
{
    if (t->opt[0]) return sel && !strcmp(sel->id, t->id) ? sel == t : available(t) && opt_on(t);
    if (t->ent >= 0 && pend[t->ent].active) return pend[t->ent].want;
    return available(t) && raw_on(t);
}

static int is_toggle(const Tile *t)
{
    return is(t, "light") || is(t, "switch") || is(t, "fan") || is(t, "input_boolean") ||
           is(t, "media_player") || is(t, "lock");
}

static int is_trigger(const Tile *t)
{
    return is(t, "scene") || is(t, "script") || is(t, "button") || is(t, "input_button");
}

static int is_lamp(const Tile *t)
{
    return (is(t, "light") || is(t, "switch") || is(t, "fan") || is(t, "input_boolean")) &&
           !(t->flags & (TF_READONLY | TF_CONFIRM));
}

static Group *group_of_tile(const Tile *t)
{
    for (int i = 0; i < dash.n; i++)
        for (int g = 0; g < dash.p[i].n; g++)
            if (t >= dash.p[i].g[g].t && t < dash.p[i].g[g].t + MAX_TILES) return &dash.p[i].g[g];
    return NULL;
}

static int lamps_on(const Group *g)
{
    int n = 0;
    for (int i = 0; g && i < g->n; i++) n += is_lamp(&g->t[i]) && is_on(&g->t[i]);
    return n;
}

/* Gehoert diese Kachel zu den Lampen, an denen man eine Szene erkennt? */
static int scene_lamp(const Group *g, const Tile *t)
{
    if (is(t, "light")) return available(t);
    for (int i = 0; i < g->n; i++)
        if (!strcmp(g->t[i].id, ID_ALLOFF)) return is_lamp(t) && available(t);
    return 0;
}

/* HA kennt keine "aktive" Szene. Aktiv ist hier die zuletzt aufgerufene der
 * Seite, solange danach keine Lampe mehr an- oder ausgegangen ist. */
static const Tile *active_scene(int page)
{
    const Page *p = &dash.p[page];
    const Tile *best = NULL;
    int on = 0;

    for (int g = 0; g < p->n; g++)
        for (int k = 0; k < p->g[g].n; k++) {
            const Tile *t = &p->g[g].t[k];
            if (!is(t, "scene") || !available(t)) continue;
            if (pend[t->ent].active) return t;
            if (ent(t)->changed > 0 && (!best || ent(t)->changed > ent(best)->changed)) best = t;
        }
    if (!best) return NULL;
    for (int g = 0; g < p->n; g++)
        for (int k = 0; k < p->g[g].n; k++) {
            const Tile *t = &p->g[g].t[k];
            if (!scene_lamp(&p->g[g], t)) continue;
            on += raw_on(t);
            if (pend[t->ent].active || ent(t)->changed > ent(best)->changed + 15) return NULL;
        }
    return on ? best : NULL;
}

static const char *tile_name(const Tile *t)
{
    const Entity *e = ent(t);
    static const char all[] = "Alle aus";
    static char b[48];
    const char *room = "";
    if (!strcmp(t->id, ID_ALLOFF) && (!t->name[0] || lang_same(t->name, all))) return T("Alle aus");
    if (t->name[0]) return t->name;
    if (!e || !e->name[0]) return t->id;
    for (int i = 0; i < dash.n; i++)
        if ((const char *)t >= (const char *)&dash.p[i] && (const char *)t < (const char *)&dash.p[i + 1])
            room = dash.p[i].title;
    dash_short_name(b, sizeof(b), e->name, room);
    return b;
}

static void update_pending(void)
{
    double t = mono_now();
    if (sel && opt_on(sel)) sel = NULL;
    if (sel && t > sel_until) {
        char b[128];
        snprintf(b, sizeof(b), T("%s hat nicht reagiert"), tile_name(sel));
        ui_say(b, RED);
        sel = NULL;
    }
    for (int i = 0; i < nitems; i++) {
        const Tile *x = items[i].t;
        int e = x->ent;
        if (e < 0) continue;
        if (pend[e].active && t >= pend[e].from) {
            if (is_trigger(x) || raw_on(x) == pend[e].want) {
                pend[e].active = 0;
            } else if (t > pend[e].until) {
                char b[128];
                pend[e].active = 0;
                if (pend[e].quiet) continue;
                snprintf(b, sizeof(b), T("%s hat nicht reagiert"), tile_name(x));
                ui_say(b, RED);
            }
        }
        if (temp[e].active) {
            /* Mehrmals Tippen sammeln und erst dann einmal senden. */
            if (!temp[e].sent && t > temp[e].at) {
                char b[48];
                snprintf(b, sizeof(b), "\"temperature\":%.1f", temp[e].v);
                ha_call("climate/set_temperature", &e, 1, b);
                temp[e].sent = 1;
                temp[e].at = t + 10;
            } else if (temp[e].sent && (fabsf(cur.e[e].b - temp[e].v) < .05f || t > temp[e].at)) {
                temp[e].active = 0;
            }
        }
    }
}

/* ------------------------------------------------------------ Bedienung */

static int send_cmd(const char *service, const int *e, int n, int want, double from, double until, int slow)
{
    double t = mono_now();
    if (ha_call(service, e, n, NULL)) { ui_say(T("Zu viele Befehle auf einmal"), RED); return -1; }
    for (int i = 0; i < n; i++) {
        pend[e[i]].active = 1;
        pend[e[i]].want = want;
        pend[e[i]].slow = slow;
        pend[e[i]].quiet = 0;
        pend[e[i]].from = t + from;
        pend[e[i]].until = t + until;
    }
    return 0;
}

static int ready(const Tile *t)
{
    char b[96];
    if (cur.conn != CONN_OK) {       /* nichts vormerken, was spaeter ueberrascht */
        ui_say(T("Keine Verbindung – nicht geschaltet"), RED);
        return 0;
    }
    if (available(t)) return 1;
    snprintf(b, sizeof(b), t->ent >= 0 ? T("%s ist gerade offline") : T("%s ist noch nicht eingerichtet"),
             tile_name(t));
    ui_say(b, AMBER);
    return 0;
}

/* dir: 1 = auf/waermer, -1 = zu/kaelter, 0 = Stopp */
static void adjust(const Tile *t, int dir)
{
    int e = t->ent;
    if (t->flags & TF_READONLY || !ready(t)) return;
    if (is(t, "cover")) {
        if (dir && t->flags & TF_CONFIRM && !(confirm_tile == t && mono_now() < confirm_until)) {
            confirm_tile = t;
            confirm_until = mono_now() + 4;
            return;
        }
        confirm_tile = NULL;
        ha_call(dir > 0 ? "cover/open_cover" : dir < 0 ? "cover/close_cover" : "cover/stop_cover",
                &e, 1, NULL);
    } else if (is(t, "climate") && dir) {
        const Entity *c = ent(t);
        float step = c->step > 0 ? c->step : .5f;
        float v = temp[e].active ? temp[e].v : c->b;
        if (v <= NO_VALUE) { ui_say(T("Diese Heizung hat gerade keinen Sollwert"), AMBER); return; }
        v = roundf(v / step) * step + dir * step;
        if (v < 5 || v > 35) return;
        temp[e].v = v;
        temp[e].active = 1;
        temp[e].sent = 0;
        temp[e].at = mono_now() + .9;
    }
}

/* Eingangswahl (z. B. am AV-Receiver): in einer Gruppe ist immer nur einer aktiv.
 * Die anderen gehen sofort aus, nicht erst mit der naechsten Antwort von HA. */
static void select_only(const Tile *t, double until)
{
    Group *g = group_of_tile(t);
    double now = mono_now();
    for (int i = 0; g && i < g->n; i++) {
        const Tile *o = &g->t[i];
        int e = o->ent;
        if (o == t || e < 0 || e == t->ent || !(o->flags & TF_ONLY_ON) || !is_on(o)) continue;
        pend[e].active = 1;
        pend[e].quiet = 1;
        pend[e].want = pend[e].slow = 0;
        pend[e].from = now + 3;
        pend[e].until = now + until;
    }
}

static void activate(const Tile *t)
{
    int e = t->ent, on, slow = t->flags & TF_SLOW;

    if (!strcmp(t->id, ID_ALLOFF)) {
        Group *g = group_of_tile(t);
        int s[MAX_TILES], n = 0;
        if (cur.conn != CONN_OK) { ready(t); return; }
        for (int i = 0; g && i < g->n; i++)
            if (is_lamp(&g->t[i]) && available(&g->t[i])) s[n++] = g->t[i].ent;
        if (n) send_cmd("homeassistant/turn_off", s, n, 0, 0, 10, 0);
        return;
    }
    if (is(t, "sensor") || is(t, "binary_sensor") || is(t, "climate") || t->flags & TF_READONLY) return;
    if (!ready(t)) return;
    if (pend[e].active && pend[e].slow) return;                /* schaltet gerade */
    if (is(t, "cover")) { adjust(t, !strcmp(ent(t)->state, "closed") ? 1 : -1); return; }

    on = is_on(t);
    if ((t->flags & TF_CONFIRM || is(t, "lock") || (t->flags & TF_CONFIRM_OFF && on)) &&
        !(t->flags & TF_ONLY_ON)) {
        if (confirm_tile != t || mono_now() > confirm_until) {
            confirm_tile = t;
            confirm_until = mono_now() + 4;
            return;
        }
        confirm_tile = NULL;
    }
    if (t->opt[0]) {
        char b[64];
        snprintf(b, sizeof(b), "\"option\":\"%s\"", t->opt);
        if (ha_call(is(t, "select") ? "select/select_option" : "input_select/select_option", &e, 1, b))
            ui_say(T("Zu viele Befehle auf einmal"), RED);
        else {
            sel = t;
            sel_until = mono_now() + 10;
        }
        return;
    }
    if (is(t, "lock"))
        send_cmd(on ? "lock/lock" : "lock/unlock", &e, 1, !on, 1, 20, 1);
    else if (is(t, "button") || is(t, "input_button"))
        send_cmd(is(t, "button") ? "button/press" : "input_button/press", &e, 1, 1, 1, 1, 0);
    else if (is_trigger(t))
        send_cmd("homeassistant/turn_on", &e, 1, 1, is(t, "scene") ? 4 : 1.5, 4, 0);
    else if (t->flags & TF_ONLY_ON) {
        if (!send_cmd("homeassistant/turn_on", &e, 1, 1, slow ? 3 : 0, slow ? 60 : 10, slow))
            select_only(t, slow ? 60 : 10);
    }
    else
        send_cmd(on ? "homeassistant/turn_off" : "homeassistant/turn_on", &e, 1, !on,
                 slow ? 3 : 0, slow ? 60 : 10, slow);
}

static int has_controls(const Item *it)
{
    return it->t->size == SZ_L && (is(it->t, "cover") || is(it->t, "climate")) &&
           !(it->t->flags & TF_READONLY);
}

static int item_at(int x, int y)
{
    if (!nscr) return -1;
    for (int i = scr_first[target]; i < scr_first[target + 1]; i++) {
        const Item *t = &items[i];
        if (x >= t->x - 4 && x < t->x + t->w + 4 && y >= t->y - 4 && y < t->y + t->h + 4) return i;
    }
    return -1;
}

static void tap(int x, int y)
{
    int i;

    if (y < 84) {
        if (x > 880) menu_open();
        return;
    }
    i = item_at(x, y);
    if (i < 0) return;
    focus = i;
    if (has_controls(&items[i])) {
        const Item *it = &items[i];
        int third = (x - it->x) * 3 / it->w;
        if (y < it->y + it->h - 70) return;          /* nur die Knopfreihe schaltet */
        if (is(it->t, "cover")) adjust(it->t, third <= 0 ? 1 : third == 1 ? 0 : -1);
        else if (third != 1) adjust(it->t, third <= 0 ? -1 : 1);
        return;
    }
    activate(items[i].t);
}

void ui_pointer(int x, int y, int down)
{
    static int was, sx, sy, lx, drag, moved;
    static float start;
    static double t0;

    if (menu_active()) { was = dragging = 0; menu_pointer(x, y, down); return; }
    if (down && !was) {
        sx = lx = x;
        sy = y;
        drag = moved = 0;
        start = pos;
        t0 = mono_now();
        focus_shown = 0;
    }
    if (down) {
        int dx = x - sx, dy = y - sy;
        lx = x;
        if (!drag && !moved && abs(dx) > 24 && abs(dx) > abs(dy)) drag = 1;
        if (!drag && abs(dy) > 24) moved = 1;
        if (drag) {
            pos = start - dx / 960.f;
            if (pos < 0) pos *= .3f;
            if (pos > nscr - 1) pos = nscr - 1 + (pos - (nscr - 1)) * .3f;
        }
        press_item = drag || moved ? -1 : item_at(x, y);
    } else if (was) {
        press_item = -1;
        if (drag) {
            float d = (sx - lx) / 960.f;
            double dt = mono_now() - t0;
            /* Langsam ab einem Fuenftel, schnelles Wischen schon frueher. */
            if (fabsf(d) > .2f || (fabsf(d) > .05f && dt < .35)) go(target + (d > 0 ? 1 : -1));
        } else if (!moved && fabsf(pos - target) < .1f) {
            tap(sx, sy);
        }
        drag = 0;
    }
    was = down;
    dragging = drag;
}

static int nearest(int dx, int dy)
{
    const Item *a = &items[focus];
    int best = -1, score = 1 << 30;
    for (int i = scr_first[target]; i < scr_first[target + 1]; i++) {
        const Item *b = &items[i];
        int gap, off;
        if (i == focus) continue;
        if (dx) {
            gap = dx > 0 ? b->x - (a->x + a->w) : a->x - (b->x + b->w);
            off = abs((b->y + b->h / 2) - (a->y + a->h / 2));
            if (b->y < a->y + a->h && a->y < b->y + b->h) off /= 4;
        } else {
            if (b->x >= a->x + a->w || a->x >= b->x + b->w) continue;
            gap = dy > 0 ? b->y - (a->y + a->h) : a->y - (b->y + b->h);
            off = abs((b->x + b->w / 2) - (a->x + a->w / 2)) / 4;
        }
        if (gap >= 0 && gap * 2 + off < score) { score = gap * 2 + off; best = i; }
    }
    return best;
}

void ui_key(int k)
{
    int b;

    if (menu_active()) { menu_key(k); return; }
    if (k == K_MENU) { menu_open(); return; }
    if (k == K_PREV) { go(target - 1); return; }
    if (k == K_NEXT) { go(target + 1); return; }
    if (!nscr || k == K_BACK || scr_first[target] == scr_first[target + 1]) return;
    if (focus < scr_first[target] || focus >= scr_first[target + 1]) {
        focus = scr_first[target];
        focus_shown = 1;
        return;
    }
    if (!focus_shown) { focus_shown = 1; return; }   /* erst zeigen, dann schalten */
    if (k == K_OK) activate(items[focus].t);
    else if (k == K_MINUS) adjust(items[focus].t, -1);
    else if (k == K_PLUS) adjust(items[focus].t, 1);
    else {
        b = nearest((k == K_RIGHT) - (k == K_LEFT), (k == K_DOWN) - (k == K_UP));
        if (b >= 0) focus = b;
        else if (k == K_RIGHT) go(target + 1);
        else if (k == K_LEFT) go(target - 1);
    }
}

/* -------------------------------------------------------------- Zeichnen */

static void decimal(char *s) { if (!lang_de()) return; for (; *s; s++) if (*s == '.') { *s = ','; return; } }

static void value_text(const Entity *e, char *out, size_t size)
{
    char *end;
    double v = strtod(e->state, &end);
    int dec;

    if (end == e->state || *end) { copy_text(out, size, e->state); return; }
    dec = !strchr(e->state, '.') || fabs(v) >= 1000 ? 0 : 1;
    if (!strcmp(e->dclass, "monetary") && fabs(v) < 1000) dec = 2;
    if (!strcmp(e->unit, "W") || !strcmp(e->unit, "ppm") || !strcmp(e->unit, "Wh") ||
        !strcmp(e->dclass, "humidity")) dec = 0;
    if (dec == 0 && fabs(v) < .5) v = 0;             /* kein "-0" */
    snprintf(out, size, "%.*f%s%s", dec, v, e->unit[0] ? " " : "", e->unit);
    decimal(out);
}

static const char *state_text(const Tile *t, char *b, size_t size)
{
    const Entity *e = ent(t);
    const char *s = e ? e->state : "", *dc = e ? e->dclass : "";
    int on = is_on(t);

    if (t->ent < 0) return T("Fehlt noch");
    if (!*s) return "…";
    if (!available(t)) return "Offline";
    if (is(t, "cover")) {
        if (!strcmp(s, "opening")) return T("Öffnet …");
        if (!strcmp(s, "closing")) return T("Schließt …");
        if (e->a > 0 && e->a < 100) { snprintf(b, size, T("%.0f %% offen"), e->a); return b; }
        return !strcmp(s, "closed") ? T("Zu") : T("Offen");
    }
    if (is(t, "climate")) {
        if (e->b <= NO_VALUE) return on ? T("An") : T("Aus");
        snprintf(b, size, T("Soll %.1f °C"), e->b);
        decimal(b);
        return b;
    }
    if (is(t, "lock")) return on ? T("Entriegelt") : T("Verriegelt");
    if (is(t, "button") || is(t, "input_button")) return T("Drücken");
    if (is(t, "script")) return on ? T("Läuft") : T("Starten");
    if (is(t, "binary_sensor")) {
        if (strstr(dc, "door") || !strcmp(dc, "window") || !strcmp(dc, "opening")) return on ? T("Offen") : T("Zu");
        if (!strcmp(dc, "motion") || !strcmp(dc, "occupancy")) return on ? T("Bewegung") : T("Ruhig");
        if (!strcmp(dc, "presence")) return on ? T("Da") : T("Weg");
        if (!strcmp(dc, "moisture")) return on ? T("Nass") : T("Trocken");
        if (!strcmp(dc, "smoke")) return on ? T("Rauch!") : T("Alles gut");
    }
    if (is(t, "sensor")) { value_text(e, b, size); return b; }
    return on ? T("An") : T("Aus");
}

static Color accent_of(const Tile *t)
{
    const Entity *e = ent(t);
    const char *dc = e ? e->dclass : "";
    if (is(t, "sensor")) {
        if (!strcmp(dc, "carbon_dioxide")) {
            /* Grenzen nach der Empfehlung des Umweltbundesamts */
            float v = (float)atof(e->state);
            return v < 1000 ? GREEN : v <= 2000 ? AMBER : RED;
        }
        if (!strcmp(dc, "battery")) return atof(e->state) <= 20 ? RED : GREEN;
        if (!strcmp(dc, "power") || !strcmp(dc, "energy") || !strcmp(dc, "gas") ||
            !strcmp(dc, "monetary")) return AMBER;
        return CYAN;
    }
    if (is(t, "climate") || is(t, "cover") || is(t, "media_player") || t->flags & TF_SLOW) return CYAN;
    if (is(t, "lock")) return is_on(t) ? AMBER : GREEN;
    return AMBER;
}

static void button(int x, int y, int w, int h, int ic, int on)
{
    d_round(x, y, w, h, CARD2);
    d_icon(ic, 1, x + w / 2, y + h / 2, on ? WHITE : FAINT);
}

/* Halbkreis aus dicht gesetzten Punkten - gedrehte Formen kann die Zeichenschicht
 * nicht. Winkel 0 = links, 1 = rechts. */
static void draw_gauge(const Tile *t, int x, int y, int w, int ok, const char *value, const char *name)
{
    static const Color col[GC_COUNT] = { GREEN, AMBER, RED, CYAN };
    const int N = 120, R = 78, cx = x + w / 2, cy = y + 104;
    static float si[121], co[121];
    float lo = t->g[0], span = t->g[t->gn] - lo, v = ok ? (float)atof(ent(t)->state) : lo;
    Color c = FAINT;
    char b[24];

    if (!co[0]) for (int i = 0; i <= N; i++) { si[i] = sinf(i * 3.14159265f / N); co[i] = -cosf(i * 3.14159265f / N); }
    for (int i = 0; i <= N; i++) {
        float at = lo + span * i / N;
        int s = 0;
        while (s < t->gn - 1 && at >= t->g[s + 1]) s++;
        d_dot(cx + co[i] * R - 6, cy - si[i] * R - 6, 12, ok ? col[t->gc[s]] : CARD2);
    }
    if (ok) {
        float f = (v - lo) / span, a, s1, c1;
        a = (f < 0 ? 0 : f > 1 ? 1 : f) * 3.14159265f;
        s1 = sinf(a);
        c1 = -cosf(a);
        for (int r = 0; r <= 62; r++) {
            float d = 7 - r * 4.5f / 62;
            d_dot(cx + c1 * r - d / 2, cy - s1 * r - d / 2, d, WHITE);
        }
        c = WHITE;
    }
    d_dot(cx - 7, cy - 7, 14, c);
    d_dot(cx - 3, cy - 3, 6, CARD);
    snprintf(b, sizeof(b), "%g", lo);
    d_text(F_REGULAR, 12, cx - R, cy + 22, 1, 50, FAINT, b);
    snprintf(b, sizeof(b), "%g", t->g[t->gn]);
    d_text(F_REGULAR, 12, cx + R, cy + 22, 1, 50, FAINT, b);
    d_text(F_BOLD, 22, cx, cy + 42, 1, w - 12, c, value);
    d_text(F_REGULAR, 14, cx, cy + 66, 1, w - 12, SUB, name);
}

/* Lange Namen erst kleiner schreiben; gekuerzt wird nur, was dann noch zu lang ist. */
static int fit(int font, int size, int w, const char *s)
{
    while (size > 12 && gfx_text_w(font, size, s) > w) size--;
    return size;
}

static void draw_item(int i, int ox, const Tile *scene)
{
    const Item *it = &items[i];
    const Tile *t = it->t;
    const Entity *e = ent(t);
    int x = it->x + ox, y = it->y, w = it->w, h = it->h, cx = x + w / 2;
    int alloff = !strcmp(t->id, ID_ALLOFF), ok = available(t), on, lit, ic;
    int busy = t->ent >= 0 && pend[t->ent].active && pend[t->ent].slow;
    int ask = confirm_tile == t && mono_now() < confirm_until;
    int sensor = is(t, "sensor");
    char b[64];
    const char *sub, *name = tile_name(t);
    Color fill = CARD, line = BORDER, ac, nc = WHITE, sc = SUB;

    on = ok && (is(t, "scene") ? scene == t : is_on(t));
    if (alloff) {
        int n = lamps_on(group_of_tile(t));
        on = 0;
        snprintf(b, sizeof(b), n ? T("%d an") : T("Alles aus"), n);
        sub = b;
        ac = n ? AMBER : SUB;
    } else {
        sub = (is(t, "scene") || t->opt[0]) && ok ? (on ? T("Aktiv") : T("Aus")) : state_text(t, b, sizeof(b));
        ac = accent_of(t);
    }
    lit = on || sensor || (is(t, "climate") && ok) || (is(t, "lock") && ok);
    if (!alloff && !lit) ac = SUB;
    if (on && !sensor && !is(t, "climate")) sc = ac;
    if (!ok) { ac = nc = sc = FAINT; lit = 0; }
    if (busy) { sub = pend[t->ent].want ? T("Schaltet ein …") : T("Schaltet aus …"); sc = CYAN; }
    if (busy && w < 130) sub = T("Schaltet …");
    if (ask) {
        sub = w < 130 ? T("Sicher?") : T("Nochmal tippen");
        sc = AMBER;
        line = AMBER;
    }
    ic = t->icon >= 0 ? t->icon : icon_for_device(t->id, e ? e->dclass : "", on);

    if (on && (is_toggle(t) || is(t, "scene") || t->opt[0]) && !is(t, "lock") && t->size != SZ_L) {
        if (ac == AMBER) {
            d_glow(x, y, w, h, ALPHA(AMBER, 46));
            fill = RGBA(58, 42, 20, 255);
            line = RGBA(214, 150, 34, 255);
        } else {
            fill = RGBA(24, 52, 66, 255);
            line = RGBA(50, 140, 168, 255);
        }
    }
    if (on && is(t, "binary_sensor")) line = AMBER;
    d_card(x, y, w, h, fill, line);

    if (t->gn && t->size == SZ_L && sensor) {
        draw_gauge(t, x, y, w, ok && e->state[0] != 'u', sub, name);
    } else if (t->size == SZ_S || t->size == SZ_T) {
        int tall = t->size == SZ_T;
        d_badge(ic, tall, cx, y + (tall ? 72 : 26), ac, lit);
        if (sensor && ok) {           /* hier ist der Wert die Hauptsache */
            d_text(F_BOLD, tall ? 18 : 16, cx, y + (tall ? 120 : 62), 1, w - 8, WHITE, sub);
            d_text(F_REGULAR, fit(F_REGULAR, 14, w - 8, name), cx, y + (tall ? 141 : 79), 1, w - 8, SUB, name);
        } else {
            d_text(F_MEDIUM, fit(F_MEDIUM, 15, w - 8, name), cx, y + (tall ? 118 : 62), 1, w - 8, nc, name);
            d_text(F_REGULAR, 14, cx, y + (tall ? 137 : 79), 1, w - 8, sc, sub);
        }
    } else if (t->size == SZ_W) {
        d_badge(ic, 1, x + 38, y + 44, ac, lit);
        if (sensor && ok) {
            d_text(F_BOLD, 18, x + 74, y + 43, 0, w - 84, WHITE, sub);
            d_text(F_REGULAR, 14, x + 74, y + 64, 0, w - 84, SUB, name);
        } else {
            d_text(F_MEDIUM, 16, x + 74, y + 42, 0, w - 84, nc, name);
            d_text(F_REGULAR, 14, x + 74, y + 63, 0, w - 84, sc, sub);
        }
    } else if (is(t, "climate") || is(t, "cover")) {
        int by = y + h - 62, bw = (w - 48) / 3, cl = is(t, "climate");
        int ctl = has_controls(it);
        d_badge(ic, 2, x + 44, y + 52, ac, lit);
        if (cl) {
            if (ok && e->a > NO_VALUE) { snprintf(b, sizeof(b), "%.1f °C", e->a); decimal(b); }
            else strcpy(b, ok ? "–" : "Offline");
            d_text(F_BOLD, 24, x + 86, y + 54, 0, w - 94, nc, b);
            d_text(F_REGULAR, 14, x + 86, y + 76, 0, w - 94, SUB, name);
        } else {
            d_text(F_MEDIUM, 17, x + 86, y + 48, 0, w - 94, nc, name);
            d_text(F_REGULAR, 14, x + 86, y + 70, 0, w - 94, sc, sub);
        }
        if (cl) {
            float v = !ok ? NO_VALUE : temp[t->ent].active ? temp[t->ent].v : e->b;
            if (ctl) {
                button(x + 16, by, bw, 46, IC_MINUS, ok);
                button(x + w - 16 - bw, by, bw, 46, IC_PLUS, ok);
            }
            if (v > NO_VALUE) { snprintf(b, sizeof(b), "%.1f°", v); decimal(b); }
            else strcpy(b, "–");
            d_text(F_BOLD, 18, cx, by + 23, 1, bw + 6,
                   ok && temp[t->ent].active ? CYAN : nc, b);
            d_text(F_REGULAR, 14, cx, by + 42, 1, bw + 6, SUB, T("Soll"));
        } else if (ctl) {
            button(x + 16, by, bw, 46, IC_CHEVRON_UP, ok);
            button(x + 24 + bw, by, bw, 46, IC_STOP, ok);
            button(x + 32 + bw * 2, by, bw, 46, IC_CHEVRON_DOWN, ok);
        }
    } else {
        int co2 = e && !strcmp(e->dclass, "carbon_dioxide") && ok;
        d_badge(ic, 2, cx, y + (co2 ? 43 : 47), ac, lit);
        if (sensor) {
            d_text(F_BOLD, 26, cx, y + (co2 ? 104 : 116), 1, w - 12, nc, sub);
            d_text(F_MEDIUM, 15, cx, y + (co2 ? 128 : 146), 1, w - 12, nc, name);
            if (co2) d_pill(cx, y + 143, ac, ac == GREEN ? T("Gute Luft") :
                                             ac == AMBER ? T("Bitte lüften") : T("Dringend lüften"));
        } else {
            int sx = cx - 22, sy = y + 150;
            d_text(F_BOLD, 18, cx, y + 109, 1, w - 12, nc, name);
            d_text(F_REGULAR, 14, cx, y + 132, 1, w - 12, sc, sub);
            if (is_toggle(t) && !(t->flags & TF_READONLY)) {
                d_round(sx, sy, 44, 24, ask ? AMBER : on ? ac : RGBA(62, 71, 89, 255));
                d_dot(on ? sx + 22 : sx + 2, sy + 2, 20, ok ? WHITE : FAINT);
            }
        }
    }
    if (press_item == i) d_round(x, y, w, h, RGBA(255, 255, 255, 22));
    if (focus_shown && focus == i) d_frame(x - 3, y - 3, w + 6, h + 6, 2, CYAN);
}

static void header(const SysInfo *s)
{
    static const char *wd[] = { "Sonntag", "Montag", "Dienstag", "Mittwoch",
                                "Donnerstag", "Freitag", "Samstag" };
    static const char *mo[] = { "Jan.", "Feb.", "März", "Apr.", "Mai", "Juni",
                                "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez." };
    char b[64];
    time_t t;
    struct tm tm;
    int scr = (int)(pos + .5f), right = 790, dots = nscr > 16 ? 16 : nscr;
    int part = 0, parts = 0;

    if (scr < 0) scr = 0;
    if (scr > nscr - 1) scr = nscr - 1;
    for (int i = 0; i < nscr; i++)          /* ein Dashboard ueber mehrere Bildschirme */
        if (scr_page[i] == scr_page[scr]) { parts++; part += i <= scr; }
    gfx_fill(0, 0, SCREEN_W, 84, HEAD);
    gfx_fill(0, 84, SCREEN_W, 1, BORDER);
    if (nscr) {
        const Page *p = &dash.p[scr_page[scr]];
        d_icon(p->icon, 2, 38, 43, SUB);
        d_text(F_BOLD, 22, 66, 42, 0, 280, WHITE, p->title);
    } else {
        d_icon(IC_HOME, 2, 38, 43, SUB);
        gfx_text(F_BOLD, 22, 66, 42, WHITE, "VitaHome");
    }
    if (cur.conn == CONN_ERROR) d_text(F_MEDIUM, 14, 66, 63, 0, 290, RED, cur.error);
    else if (cur.conn == CONN_OK && parts > 1) {
        snprintf(b, sizeof(b), T("Seite %d von %d"), part, parts);
        gfx_text(F_REGULAR, 14, 66, 63, SUB, b);
    }
    else gfx_text(F_REGULAR, 14, 66, 63, SUB, cur.conn == CONN_OK ? "Dashboard" :
                  cur.conn == CONN_SETUP ? T("Nicht eingerichtet") : T("Verbinde …"));

    if (nscr > 1 && nscr <= 16)
        for (int i = 0; i < dots; i++)
            d_dot(480 - dots * 7 + i * 14 + 3, 38, 8, i == scr ? WHITE : RGBA(70, 80, 99, 255));
    else if (nscr > 16) {
        snprintf(b, sizeof(b), "%d / %d", scr + 1, nscr);
        d_text(F_MEDIUM, 14, 480, 47, 1, 100, SUB, b);
    }

    t = cur.local_time ? (time_t)(cur.local_time + (long long)(mono_now() - cur.local_at))
                       : (time_t)s->local_time;
    gmtime_r(&t, &tm);               /* t ist schon Ortszeit */
    snprintf(b, sizeof(b), "%02d:%02d", tm.tm_hour, tm.tm_min);
    d_text(F_BOLD, 22, right, 42, 2, 200, WHITE, b);
    if (lang_de()) snprintf(b, sizeof(b), "%s, %d. %s", wd[tm.tm_wday], tm.tm_mday, mo[tm.tm_mon]);
    else snprintf(b, sizeof(b), "%s, %s %d", T(wd[tm.tm_wday]), T(mo[tm.tm_mon]), tm.tm_mday);
    d_text(F_REGULAR, 14, right, 63, 2, 200, SUB, b);

    gfx_fill(806, 24, 1, 40, BORDER);
    d_icon(s->wifi ? IC_WIFI : IC_WIFI_OFF, 0, 842, 34, s->wifi ? SUB : RED);
    if (s->battery >= 0) {
        Color c = s->charging ? GREEN : s->battery <= 20 ? RED : SUB;
        int w, x;
        snprintf(b, sizeof(b), "%d %%", s->battery);
        w = 22 + gfx_text_w(F_REGULAR, 14, b);
        x = 842 - w / 2;
        gfx_fill(x, 53, 14, 9, c);                        /* Batterie */
        gfx_fill(x + 1, 54, 12, 7, HEAD);
        gfx_fill(x + 2, 55, (10 * s->battery + 99) / 100, 5, c);
        gfx_fill(x + 14, 56, 2, 3, c);
        gfx_text(F_REGULAR, 14, x + 22, 63, c, b);
    }
    gfx_fill(879, 24, 1, 40, BORDER);
    d_icon(IC_COG, 1, 920, 43, WHITE);
}

/* Grossbuchstaben, auch fuer Umlaute und andere Zeichen aus Latin-1 */
static void upper(char *d, size_t size, const char *s)
{
    copy_text(d, size, s);
    for (unsigned char *p = (unsigned char *)d; *p; p++) {
        if (*p >= 'a' && *p <= 'z') *p -= 32;
        else if (*p == 0xC3 && p[1] >= 0xA0 && p[1] != 0xB7 && p[1] != 0xBF) *++p -= 32;
    }
}

void ui_draw(const Model *m, const SysInfo *s)
{
    cur = *m;
    if (!dragging) {                 /* zum Ziel gleiten */
        pos += (target - pos) * .25f;
        if (fabsf(target - pos) < .002f) pos = target;
    }
    if (cur.cmd_failed != seen_failed) {
        char b[128];
        seen_failed = cur.cmd_failed;
        sel = NULL;
        memset(pend, 0, sizeof(pend));
        memset(temp, 0, sizeof(temp));
        snprintf(b, sizeof(b), T("Nicht geschaltet: %s"), cur.cmd_error);
        ui_say(b, RED);
    }
    update_pending();
    update_visible();

    gfx_begin(BG);
    if (menu_active()) {
        menu_draw(m);
    } else {
        int first = (int)floorf(pos);
        for (int scr = first; scr <= first + 1; scr++) {
            int ox = (int)lroundf((scr - pos) * SCREEN_W);
            const Tile *scene;
            if (scr < 0 || scr >= nscr || ox <= -SCREEN_W || ox >= SCREEN_W) continue;
            scene = active_scene(scr_page[scr]);
            for (int i = 0; i < nheads; i++)
                if (heads[i].scr == scr) {
                    char b[40];
                    upper(b, sizeof(b), heads[i].s);
                    gfx_text(F_MEDIUM, 14, heads[i].x + ox, heads[i].y, SUB, b);
                }
            for (int i = scr_first[scr]; i < scr_first[scr + 1]; i++) draw_item(i, ox, scene);
        }
        if (!nscr) {
            d_text(F_BOLD, 22, 480, 280, 1, 800, WHITE, T("Noch keine Dashboards"));
            d_text(F_REGULAR, 16, 480, 312, 1, 800, SUB,
                   T("Oben rechts auf das Zahnrad tippen oder START drücken."));
        }
        header(s);
    }
    if (mono_now() < toast_until) {
        int w = gfx_text_w(F_MEDIUM, 16, toast) + 48;
        if (w > 900) w = 900;
        d_round(480 - w / 2, 478, w, 42, RGBA(36, 43, 57, 250));
        d_frame(480 - w / 2, 478, w, 42, 1, toast_col);
        d_text(F_MEDIUM, 16, 480, 505, 1, w - 30, WHITE, toast);
    }
}
