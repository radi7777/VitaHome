#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dash.h"
#include "icons.h"
#include "lang.h"
#include "util.h"

Dash dash;

static const char *const size_name[SZ_COUNT] = { "S", "W", "T", "L" };
static const struct { const char *name; int bit; } flag_name[] = {
    { "confirm", TF_CONFIRM }, { "confirm_off", TF_CONFIRM_OFF }, { "slow", TF_SLOW },
    { "only_on", TF_ONLY_ON }, { "readonly", TF_READONLY }
};
#define NFLAGS ((int)(sizeof(flag_name) / sizeof(flag_name[0])))

/* IDs landen ungeschuetzt in Template und JSON, also nur das Noetige erlauben. */
static int id_ok(const char *s)
{
    int dot = 0;
    if (!strcmp(s, ID_ALLOFF) || !strcmp(s, ID_EMPTY)) return 1;
    for (; *s; s++) {
        if (*s == '.') dot++;
        else if (!islower((unsigned char)*s) && !isdigit((unsigned char)*s) && *s != '_') return 0;
    }
    return dot == 1;
}

static int is_select(const char *id) { return in_domain(id, "input_select") || in_domain(id, "select"); }

/* "geraet=Option" zerlegen. Die Option landet in JSON. 0 = ok */
static int option(char *s, char *id, size_t isize, char *opt, size_t osize)
{
    char *o = strchr(s, '=');
    if (o) *o++ = 0;
    s = trim(s);
    if (!id_ok(s) || !strchr(s, '.') || strlen(s) >= isize || !o) return -1;
    o = trim(o);
    if (!*o || strlen(o) >= osize) return -1;
    if (strpbrk(o, "\"\\")) return -1;
    for (char *p = o; *p; p++) if ((unsigned char)*p < ' ') return -1;
    strcpy(id, s);
    strcpy(opt, o);
    return 0;
}

/* Erstes Feld einer Kachel. 0 = ok */
static int tile_id(Tile *t, char *s)
{
    char *at;
    if (!strchr(s, '=')) {
        if (!id_ok(s) || strlen(s) >= sizeof(t->id)) return -1;
        strcpy(t->id, s);
        return 0;
    }
    at = strstr(s, " @ ");
    if (at) *at = 0;
    if (option(s, t->id, sizeof(t->id), t->opt, sizeof(t->opt)) || !is_select(t->id)) return -1;
    return at ? option(at + 3, t->sid, sizeof(t->sid), t->sopt, sizeof(t->sopt)) : 0;
}

int in_domain(const char *id, const char *d)
{
    size_t n = strlen(d);
    return !strncmp(id, d, n) && id[n] == '.';
}

/* --------------------------------------------------------------- Symbole */

int icon_by_name(const char *name)
{
    for (int i = 0; i < IC_COUNT; i++) if (!strcmp(icon_names[i], name)) return i;
    return -1;
}

static int has(const char *s, const char *words)        /* words: "bad|bath" */
{
    char w[24];
    while (*words) {
        size_t n = strcspn(words, "|");
        snprintf(w, sizeof(w), "%.*s", (int)n, words);
        if (strstr(s, w)) return 1;
        words += n + (words[n] == '|');
    }
    return 0;
}

static void lower(char *d, size_t size, const char *s)
{
    copy_text(d, size, s);
    for (; *d; d++) *d = (char)tolower((unsigned char)*d);
}

int icon_for_area(const char *title)
{
    static const struct { const char *words; int ic; } map[] = {
        { "wohn|living|lounge", IC_SOFA }, { "schlaf|bed|gäste|guest", IC_BED },
        { "küche|kuche|kitchen", IC_COUNTERTOP }, { "ess|dining", IC_SILVERWARE_FORK_KNIFE },
        { "bad|bath|dusch", IC_SHOWER }, { "toil|wc|klo", IC_TOILET },
        { "büro|buro|office|arbeit|study", IC_DESK }, { "kind|kid|child|baby", IC_TEDDY_BEAR },
        { "flur|diele|hall|eingang|entr", IC_DOOR }, { "treppe|stair", IC_STAIRS },
        { "keller|basement|cellar|hobby", IC_STAIRS_DOWN },
        { "garten|garden|terrass|balkon|yard|outdoor", IC_FLOWER },
        { "dach|attic|loft", IC_HOME_ROOF }, { "garage|carport|hof", IC_GARAGE },
        { "auto|car", IC_CAR }, { "system|server|netz|tech", IC_SERVER },
        { "energ|strom|solar|power", IC_LIGHTNING_BOLT }, { "wasch|laundry", IC_WASHING_MACHINE },
    };
    char t[40];
    lower(t, sizeof(t), title);
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (has(t, map[i].words)) return map[i].ic;
    return IC_HOME;
}

int icon_for_device(const char *id, const char *dc, int on)
{
    if (!strcmp(id, ID_ALLOFF)) return IC_POWER;
    if (in_domain(id, "light")) return IC_LIGHTBULB;
    if (in_domain(id, "switch") || in_domain(id, "input_boolean")) return IC_POWER_SOCKET_DE;
    if (in_domain(id, "cover")) return IC_BLINDS_HORIZONTAL;
    if (in_domain(id, "climate")) return IC_RADIATOR;
    if (in_domain(id, "fan")) return IC_FAN;
    if (in_domain(id, "lock")) return on ? IC_LOCK_OPEN_VARIANT : IC_LOCK;
    if (in_domain(id, "scene") || is_select(id)) return IC_PALETTE;
    if (in_domain(id, "script")) return IC_SCRIPT_TEXT;
    if (in_domain(id, "media_player")) return IC_SPEAKER;
    if (in_domain(id, "button") || in_domain(id, "input_button")) return IC_GESTURE_TAP_BUTTON;
    if (in_domain(id, "binary_sensor")) {
        if (has(dc, "motion|occupancy|presence")) return IC_MOTION_SENSOR;
        if (!strcmp(dc, "door") || !strcmp(dc, "garage_door")) return IC_DOOR;
        if (has(dc, "window|opening")) return on ? IC_WINDOW_OPEN_VARIANT : IC_WINDOW_CLOSED_VARIANT;
        return IC_EYE;
    }
    if (!strcmp(dc, "temperature")) return IC_THERMOMETER;
    if (!strcmp(dc, "humidity") || !strcmp(dc, "water") || !strcmp(dc, "moisture")) return IC_WATER_PERCENT;
    if (!strcmp(dc, "carbon_dioxide")) return IC_MOLECULE_CO2;
    if (!strcmp(dc, "power") || !strcmp(dc, "energy")) return IC_LIGHTNING_BOLT;
    if (!strcmp(dc, "battery")) return IC_BATTERY_HIGH;
    if (!strcmp(dc, "gas")) return IC_METER_GAS;
    if (!strcmp(dc, "monetary")) return IC_CASH;
    if (!strcmp(id, ID_EMPTY)) return IC_HELP_CIRCLE_OUTLINE;
    return IC_GAUGE;
}

/* ----------------------------------------------------------------- Datei */

static const char *const gauge_color[GC_COUNT] = { "green", "amber", "red", "cyan" };

/* "0 red 100 amber 500 green 4000" */
static void gauge_parse(Tile *t, char *s)
{
    int n = 0;
    t->gn = 0;
    for (char *w = strtok(s, " "); w; w = strtok(NULL, " ")) {
        char *end;
        int c = 0;
        t->g[n] = strtof(w, &end);
        if (end == w || *end || !(fabsf(t->g[n]) < 1e7f) || (n && t->g[n] <= t->g[n - 1])) return;
        if (n == 3 || !(w = strtok(NULL, " "))) { t->gn = (unsigned char)n; return; }
        while (c < GC_COUNT && strcmp(w, gauge_color[c])) c++;
        if (c == GC_COUNT) return;
        t->gc[n++] = (unsigned char)c;
    }
}

int dash_load(const char *path)
{
    char line[400];
    Page *p = NULL;
    Group *g = NULL;
    FILE *f = fopen(path, "r");

    memset(&dash, 0, sizeof(dash));
    if (!f) return -1;
    while (fgets(line, sizeof(line), f)) {
        char *k = trim(line), *v = strchr(k, '='), *a[6];
        if (*k == '#' || !v) continue;
        *v++ = 0;
        k = trim(k);
        split(v, '|', a, 6);
        for (int i = 0; i < 6; i++) a[i] = trim(a[i]);
        if (!strcmp(k, "page")) {
            p = dash_add_page(a[0], *a[1] ? icon_by_name(a[1]) : -1);
            g = NULL;
        } else if (!strcmp(k, "group") && p && p->n < MAX_GROUPS) {
            g = &p->g[p->n++];
            copy_text(g->title, sizeof(g->title), a[0]);
        } else if (!strcmp(k, "tile") && g && g->n < MAX_TILES) {
            Tile *t = &g->t[g->n];
            if (tile_id(t, a[0])) { memset(t, 0, sizeof(*t)); continue; }
            g->n++;
            copy_text(t->name, sizeof(t->name), a[1]);
            t->icon = *a[2] ? (short)icon_by_name(a[2]) : -1;
            for (int i = 0; i < SZ_COUNT; i++) if (!strcmp(a[3], size_name[i])) t->size = i;
            for (char *w = strtok(a[4], ", "); w; w = strtok(NULL, ", "))
                for (int i = 0; i < NFLAGS; i++)
                    if (!strcmp(w, flag_name[i].name)) t->flags |= flag_name[i].bit;
            gauge_parse(t, a[5]);
        }
    }
    fclose(f);
    return dash.n;
}

/* Erst daneben schreiben, dann tauschen - ein leerer Akku soll keine halbe
 * Datei hinterlassen. Die vorige Fassung bleibt als .bak liegen. */
int dash_save(const char *path)
{
    char tmp[200], bak[200];
    FILE *f;
    int bad;

    snprintf(tmp, sizeof(tmp), "%s.new", path);
    snprintf(bak, sizeof(bak), "%s.bak", path);
    f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "# VitaHome - Dashboards\n"
               "# tile = entity | name | icon | S W T L | confirm,confirm_off,slow,only_on,readonly | gauge\n"
               "# entity: input_select.x=Option @ input_select.y=Option (sets x, active while y matches)\n"
               "# gauge = 0 red 20 amber 50 green 100\n");
    for (int i = 0; i < dash.n; i++) {
        Page *p = &dash.p[i];
        fprintf(f, "\npage = %s | %s\n", p->title, p->icon >= 0 ? icon_names[p->icon] : "");
        for (int j = 0; j < p->n; j++) {
            fprintf(f, "group = %s\n", p->g[j].title);
            for (int k = 0; k < p->g[j].n; k++) {
                Tile *t = &p->g[j].t[k];
                const char *sep = "";
                fprintf(f, "tile = %s", t->id);
                if (t->opt[0]) fprintf(f, "=%s", t->opt);
                if (t->sid[0]) fprintf(f, " @ %s=%s", t->sid, t->sopt);
                fprintf(f, " | %s | %s | %s | ", t->name,
                        t->icon >= 0 ? icon_names[t->icon] : "", size_name[t->size]);
                for (int b = 0; b < NFLAGS; b++)
                    if (t->flags & flag_name[b].bit) { fprintf(f, "%s%s", sep, flag_name[b].name); sep = ","; }
                if (t->gn) {
                    fprintf(f, " | %g", t->g[0]);
                    for (int b = 0; b < t->gn; b++) fprintf(f, " %s %g", gauge_color[t->gc[b]], t->g[b + 1]);
                }
                fputc('\n', f);
            }
        }
    }
    bad = ferror(f);
    if (fclose(f) || bad) { remove(tmp); return -1; }
    remove(bak);
    rename(path, bak);
    return rename(tmp, path) ? -1 : 0;
}

static short bind_id(char (*ids)[96], int *n, const char *id)
{
    int x = 0;
    if (!strchr(id, '.')) return -1;
    while (x < *n && strcmp(ids[x], id)) x++;
    if (x == *n) {
        if (*n == MAX_ENT) return -1;
        strcpy(ids[(*n)++], id);
    }
    return (short)x;
}

void dash_bind(void)
{
    static char ids[MAX_ENT][96];
    int n = 0;

    for (int i = 0; i < dash.n; i++)
        for (int j = 0; j < dash.p[i].n; j++)
            for (int k = 0; k < dash.p[i].g[j].n; k++) {
                Tile *t = &dash.p[i].g[j].t[k];
                t->ent = bind_id(ids, &n, t->id);
                t->sent = bind_id(ids, &n, t->sid);
            }
    ha_set_entities(ids, n);
}

/* ------------------------------------------------------------ Bearbeiten */

Page *dash_add_page(const char *title, int icon)
{
    Page *p;
    if (dash.n >= MAX_PAGES) return NULL;
    p = &dash.p[dash.n++];
    memset(p, 0, sizeof(*p));
    copy_text(p->title, sizeof(p->title), *title ? title : "Dashboard");
    p->icon = (short)(icon >= 0 ? icon : icon_for_area(p->title));
    return p;
}

void dash_remove_page(int i)
{
    memmove(&dash.p[i], &dash.p[i + 1], (--dash.n - i) * sizeof(Page));
}

int dash_move_page(int i, int dir)
{
    static Page tmp;
    int j = i + dir;
    if (j < 0 || j >= dash.n) return i;
    tmp = dash.p[i];
    dash.p[i] = dash.p[j];
    dash.p[j] = tmp;
    return j;
}

Tile *dash_find(Page *p, const char *id)
{
    for (int i = 0; i < p->n; i++)
        for (int k = 0; k < p->g[i].n; k++)
            if (!strcmp(p->g[i].t[k].id, id)) return &p->g[i].t[k];
    return NULL;
}

void dash_remove_tile(Page *p, int g, int t)
{
    Group *gr = &p->g[g];
    int real = 0;

    memmove(&gr->t[t], &gr->t[t + 1], (--gr->n - t) * sizeof(Tile));
    for (int i = 0; i < gr->n; i++) real += gr->t[i].id[0] != '@';
    if (!real) memmove(gr, gr + 1, (--p->n - g) * sizeof(Group));
}

void dash_remove_device(Page *p, const char *id)
{
    for (int i = 0; i < p->n; i++)
        for (int k = 0; k < p->g[i].n; k++)
            if (!strcmp(p->g[i].t[k].id, id)) { dash_remove_tile(p, i, k); return; }
}

void dash_move_tile(Page *p, int *g, int *t, int dir)
{
    Group *a = &p->g[*g];
    Tile x = a->t[*t];
    int j = *t + dir;

    if (j >= 0 && j < a->n) {
        a->t[*t] = a->t[j];
        a->t[j] = x;
        *t = j;
        return;
    }
    /* Am Rand der Gruppe in die Nachbargruppe wechseln. */
    j = *g + dir;
    if (j < 0 || j >= p->n || p->g[j].n >= MAX_TILES || a->n < 2) return;
    memmove(&a->t[*t], &a->t[*t + 1], (--a->n - *t) * sizeof(Tile));
    if (dir > 0) {
        memmove(&p->g[j].t[1], &p->g[j].t[0], p->g[j].n * sizeof(Tile));
        p->g[j].t[0] = x;
        *t = 0;
    } else {
        p->g[j].t[p->g[j].n] = x;
        *t = p->g[j].n;
    }
    p->g[j].n++;
    *g = j;
}

/* --------------------------------------------------------- Aus HA anlegen */

static const char *const groups[] = {
    "Klima", "Beleuchtung", "Rollos", "Steckdosen", "Szenen", "Fenster & Türen", "Geräte", "Werte"
};

static int group_of(const CatItem *c)
{
    if (in_domain(c->id, "light")) return 1;
    if (in_domain(c->id, "cover")) return 2;
    if (in_domain(c->id, "switch") || in_domain(c->id, "input_boolean")) return 3;
    if (in_domain(c->id, "scene") || in_domain(c->id, "script")) return 4;
    if (in_domain(c->id, "binary_sensor"))
        return has(c->dclass, "door|window|opening") ? 5 : 7;
    if (in_domain(c->id, "climate")) return 0;
    if (in_domain(c->id, "sensor"))
        return has(c->dclass, "temperature|humidity|carbon_dioxide") ? 0 : 7;
    return 6;
}

const char *dash_group_title(const Group *g)
{
    for (size_t i = 0; i < sizeof(groups) / sizeof(groups[0]); i++)
        if (lang_same(g->title, groups[i])) return T(groups[i]);
    return g->title;
}

/* Namen kommen immer aus HA. Nur fuer die Anzeige faellt weg, was doppelt ist:
 * "Küche Fenster Links Küche Fenster Links" und der Raum vor "Wohnzimmer Stehlampe". */
void dash_short_name(char *out, size_t size, const char *name, const char *room)
{
    char n[48];
    size_t l, a = strlen(room);

    copy_text(n, sizeof(n), name);
    l = strlen(n);
    if (l % 2 && n[l / 2] == ' ' && !strncmp(n, n + l / 2 + 1, l / 2)) n[l / 2] = 0;
    if (a && !strncmp(n, room, a) && n[a] == ' ' && n[a + 1]) memmove(n, n + a + 1, strlen(n + a));
    copy_text(out, size, n);
}

int dash_add_device(Page *p, const CatItem *c)
{
    const char *de = groups[group_of(c)], *title = T(de);
    Group *g = NULL;
    Tile *t;

    for (int i = 0; i < p->n; i++) if (lang_same(p->g[i].title, de)) g = &p->g[i];
    if (!g) {
        if (p->n >= MAX_GROUPS) return -1;
        g = &p->g[p->n++];
        memset(g, 0, sizeof(*g));
        copy_text(g->title, sizeof(g->title), title);
    }
    if (g->n >= MAX_TILES) return -1;
    t = &g->t[g->n];
    if (g->n && !strcmp(g->t[g->n - 1].id, ID_ALLOFF)) { *t = t[-1]; t--; }  /* bleibt hinten */
    g->n++;
    memset(t, 0, sizeof(*t));
    strcpy(t->id, c->id);
    t->icon = -1;
    t->ent = -1;
    if (in_domain(c->id, "climate") || in_domain(c->id, "cover")) t->size = SZ_L;
    if (in_domain(c->id, "scene") || in_domain(c->id, "script")) t->size = SZ_T;
    /* Hinter einer Steckdose kann alles haengen, ein Schloss erst recht. */
    if (in_domain(c->id, "switch")) t->flags = TF_CONFIRM_OFF;
    if (in_domain(c->id, "lock")) t->flags = TF_READONLY;
    if (in_domain(c->id, "cover") && has(c->dclass, "garage|gate|door")) t->flags = TF_CONFIRM;
    return 0;
}

/* Technische Schalter, die kaum jemand auf einem Dashboard haben will. */
static int is_clutter(const CatItem *c)
{
    if (in_domain(c->id, "button") &&
        (has(c->id, "_refresh|_reload|_reconnect|_update") || has(c->dclass, "restart|update|identify"))) return 1;
    return has(c->id, "_dnd|internet_access|config_|_identify|cpu_|apparent_|reactive_|"
                      "auto_upgrade|_restart|_reboot|_battery|_current_temperature");
}

int dash_from_area(const char *area)
{
    Page *p = dash_add_page(area, -1);

    if (!p) return -1;
    for (int want = 0; want < 7; want++) {        /* T("Werte") nur von Hand */
        int n = 0;
        for (int i = 0; i < catalog_n && n < 15; i++) {
            const CatItem *c = &catalog[i];
            if (strcmp(c->area, area) || group_of(c) != want || is_clutter(c)) continue;
            if (!dash_add_device(p, c)) n++;
        }
        if (want == 1 && n > 1) {
            Group *g = &p->g[p->n - 1];
            Tile *t = &g->t[g->n++];
            memset(t, 0, sizeof(*t));
            strcpy(t->id, ID_ALLOFF);
            t->icon = -1;
            t->ent = -1;
        }
    }
    if (!p->n) { dash.n--; return -1; }           /* nichts Brauchbares im Raum */
    return dash.n - 1;
}
