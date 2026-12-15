/* Spielt Bedienung gegen host/mock_ha.py durch und speichert Bilder.
 * test <dashboards.txt> <arbeitsordner> <stopp-datei> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/dash.h"
#include "../src/gfx.h"
#include "../src/lang.h"
#include "../src/ui.h"
#include "../src/websetup.h"
#include "../src/util.h"
extern unsigned char fb[SCREEN_H][SCREEN_W][3];
extern const char *host_input;
static Model m;
static SysInfo s = { 87, 0, 1, 0 };
static int fails;
static void frames(double sec)
{
    double e = mono_now() + sec;
    do { ha_snapshot(&m); ui_draw(&m, &s); ui_pointer(0, 0, 0); usleep(8000); } while (mono_now() < e);
}
static void shot(const char *n)
{
    char p[160]; FILE *f;
    ha_snapshot(&m); ui_draw(&m, &s);
    snprintf(p, sizeof(p), "host/out/%s.ppm", n);
    f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H); fwrite(fb, 1, sizeof(fb), f); fclose(f);
}
static void tap(int x, int y) { ui_pointer(x, y, 1); ui_pointer(x, y, 0); ui_draw(&m, &s); }
static void swipe(int dir)
{
    for (int i = 0; i <= 10; i++) { ui_pointer(480 - dir * i * 40, 300, 1); ui_draw(&m, &s); usleep(5000); }
    ui_pointer(0, 0, 0);
    frames(.6);
}
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); fflush(stdout); fails += !ok; }
static const Entity *en(const char *id) { for (int i = 0; i < m.n; i++) if (!strcmp(m.e[i].id, id)) return &m.e[i]; return &m.e[MAX_ENT - 1]; }
static int st(const char *id, const char *v) { return !strcmp(en(id)->state, v); }
static void row(int i) { tap(400, 98 + i * 54 + 20); frames(.1); }
static int page(const char *t) { for (int i = 0; i < dash.n; i++) if (!strcmp(dash.p[i].title, t)) return i; return -1; }

int main(int argc, char **argv)
{
    char cfg[200], dp[200], cmd[900], n[64];
    int before;
    if (argc < 4 || gfx_init("fonts")) return 2;
    snprintf(cfg, sizeof(cfg), "%s/config.txt", argv[2]);
    snprintf(dp, sizeof(dp), "%s/dash.txt", argv[2]);
    ui_init();
    ha_start();

    puts("-- IP-Adresse pruefen");
    {
        static const struct { const char *in, *out; } t[] = {
            { "192.168.1.20", "192.168.1.20:8123" }, { " 192.168.1.10:8123 ", "192.168.1.10:8123" },
            { "http://192.168.1.10:8123/", "192.168.1.10:8123" }, { "HTTP://10.0.0.2:80/lovelace/0", "10.0.0.2:80" },
            { "https://10.0.0.2", NULL }, { "HTTPS://ha.example.org:8123", NULL }, { "http://homeassistant.local:8123/", NULL },
            { "homeassistant", NULL }, { "", NULL }, { "192.168.1", NULL }, { "192.168.1.256", NULL },
            { "192.168.1.10.5", NULL }, { "192.168.1.10:", NULL }, { "192.168.1.10:99999", NULL },
            { "192.168.1.10:0", NULL }, { "192.168.1.10abc", NULL }, { "0.0.0.0", NULL }, { "99999999999.1.1.1", NULL },
        };
        for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
            char o[160] = "alt", w[220];
            int r = ip_address(t[i].in, o, sizeof(o));
            snprintf(w, sizeof(w), "'%s'", t[i].in);
            check(w, t[i].out ? !r && !strcmp(o, t[i].out) : r && !strcmp(o, "alt"));
        }
    }

    { char o[40]; check("https eigens gemeldet", ip_address(" https://10.0.0.2", o, 40) == IP_HTTPS && ip_address("ha.local", o, 40) != IP_HTTPS); }
    puts("-- Erster Start eines neuen Nutzers");
    check("keine Dashboards", dash_load(dp) < 0);
    menu_init(cfg, dp); ui_reload(); menu_open(); frames(.3);
    shot("neu-1-willkommen");
    host_input = "homeassistant.local:8123"; row(0); shot("neu-1b-nur-ip");
    { Config c; check("Tastatur: Name abgelehnt", config_load(cfg, &c) || !c.host[0]); }
    host_input = "https://192.168.1.10:8123"; row(0); shot("neu-1c-https");
    host_input = " 127.0.0.1:18123 "; row(0);
    host_input = "falsch"; row(1); frames(.6);
    check("falsches Token erkannt", m.conn == CONN_ERROR && strstr(m.error, "Token"));
    row(2); frames(.2); shot("neu-2-web");
    snprintf(cmd, sizeof(cmd), "curl -s -d 'code=000&host=boese&token=x' http://127.0.0.1:8080/ | grep -q 'stimmt nicht'");
    check("Webseite: falscher Code abgelehnt", !system(cmd));
    snprintf(cmd, sizeof(cmd), "curl -s --data-urlencode code=%s --data-urlencode host=http://homeassistant.local:8123/ --data-urlencode token=test http://127.0.0.1:8080/ | grep -q 'class=m>Bitte die IP-Adresse'", web_code());
    check("Webseite: Name abgelehnt", !system(cmd));
    snprintf(cmd, sizeof(cmd), "curl -s --data-urlencode code=%s --data-urlencode host=https://192.168.1.10:8123 --data-urlencode token=test http://127.0.0.1:8080/ | grep -q 'class=m>https:// geht noch nicht'", web_code());
    check("Webseite: https abgelehnt", !system(cmd));
    check("Webseite: Formular vollstaendig", !system("curl -s http://127.0.0.1:8080/ | tee host/out/form.html | grep -q '</button></form>'"));
    snprintf(cmd, sizeof(cmd), "curl -s --data-urlencode code=%s --data-urlencode host=127.0.0.1:18123 --data-urlencode token=test http://127.0.0.1:8080/ | grep -q Gesendet", web_code());
    check("Webseite: Token angenommen", !system(cmd));
    frames(1);
    check("verbunden", m.conn == CONN_OK);
    shot("neu-3-verbunden");
    host_input = "Schorsch"; row(7);
    check("Leer anfangen: ein leeres Dashboard", dash.n == 1 && !dash.p[0].n && !strcmp(dash.p[0].title, "Schorsch"));
    ui_key(K_MENU); frames(.1); menu_open(); frames(.1); row(1);
    for (int i = 0; i < 70; i++) { ui_pointer(300, 98 + 2 * 54 + 20, 1); ui_draw(&m, &s); usleep(8000); }
    ui_pointer(0, 0, 0); frames(.1); shot("loeschen");
    check("langes Druecken loescht nicht sofort", dash.n == 1);
    row(2); check("Abbrechen behaelt es", dash.n == 1);
    for (int i = 0; i < 70; i++) { ui_pointer(300, 98 + 2 * 54 + 20, 1); ui_draw(&m, &s); usleep(8000); }
    ui_pointer(0, 0, 0); frames(.1); row(1); check("Ja loescht", !dash.n);
    { static Dash keep; keep = dash; check("auch in der Datei geloescht", dash_load(dp) <= 0); dash = keep; }
    ui_key(K_BACK); frames(.1); shot("start-auswahl"); row(0); frames(.1);
    row(6); frames(1);
    check("Dashboards aus Raeumen angelegt", dash.n >= 8);
    check("Dnd-Schalter nicht uebernommen", page("Wohnzimmer") >= 0 && !dash_find(&dash.p[page("Wohnzimmer")], "light.smart_switch_1_dnd"));
    check("technische Knoepfe nicht uebernommen", !dash_find(&dash.p[page("Wohnzimmer")], "button.smart_switch_1_refresh") &&
          !dash_find(&dash.p[page("Wohnzimmer")], "button.smart_switch_1_reload") && !dash_find(&dash.p[page("Wohnzimmer")], "button.fritz_reconnect"));
    check("normaler Knopf schon", dash_find(&dash.p[page("Wohnzimmer")], "button.kaffee") != NULL);
    ui_key(K_MENU); frames(.8);
    check("Einstellungen zu", !menu_active());
    ui_goto_page(page("Wohnzimmer")); frames(.6); shot("neu-4-auto-wohnzimmer");
    ui_goto_page(page("Schlafzimmer")); frames(.6); shot("neu-5-auto-schlafzimmer");

    check("Namen kommen aus HA", !dash_find(&dash.p[page("Wohnzimmer")], "light.tisch")->name[0]);
    puts("-- Sprache");
    menu_open(); frames(.1); row(3); row(3); frames(.1); check("Englisch gewaehlt", !lang_de()); shot("en-menu");
    ui_key(K_MENU); frames(.2); ui_goto_page(page("Schlafzimmer")); frames(.6); shot("en-auto-schlafzimmer");
    menu_open(); frames(.1); row(0); shot("en-verbindung"); row(2); frames(.2); shot("en-web");
    check("Webseite englisch", !system("curl -s http://127.0.0.1:8080/ | grep -q 'Send to the Vita'"));
    ui_key(K_MENU); frames(.1); { Config c; check("Sprache gespeichert", !config_load(cfg, &c) && c.lang == LANG_EN && !strcmp(c.token, "test")); }
    menu_open(); frames(.1); row(3); check("Automatisch = Deutsch", lang_de()); ui_key(K_MENU); frames(.2);

    puts("-- Standby");
    { Config c; check("Vorgabe 5 Minuten", menu_standby() == 5);
      menu_open(); frames(.1); row(4); shot("standby");
      check("10 Minuten gespeichert", menu_standby() == 10 && !config_load(cfg, &c) && c.standby == 10);
      row(4); row(4); row(4); shot("standby-nie"); check("Nie gespeichert", !menu_standby() && !config_load(cfg, &c) && !c.standby && !strcmp(c.token, "test"));
      row(4); row(4); row(4); check("wieder 5", menu_standby() == 5);
      row(0); row(2); check("kein Standby bei offener Webseite", !menu_standby()); ui_key(K_MENU); frames(.2); }

    puts("-- Dashboards bearbeiten");
    before = dash.n;
    tap(920, 43); frames(.1); check("Zahnrad oeffnet Einstellungen", menu_active());
    shot("menu-1"); row(1); shot("menu-2-dashboards");
    host_input = "Mein | Zimmer"; row(1);
    check("leeres Dashboard angelegt", dash.n == before + 1 && !strcmp(dash.p[dash.n - 1].title, "Mein   Zimmer"));
    row(0); frames(.1); shot("menu-3-geraete-aus"); row(0); shot("menu-4-ohne-raum"); row(0); row(1);
    check("zwei Geraete hinzugefuegt", dash_find(&dash.p[dash.n - 1], "switch.beamer") && dash_find(&dash.p[dash.n - 1], "switch.playstation"));
    row(1); check("eins wieder entfernt", !dash_find(&dash.p[dash.n - 1], "switch.playstation"));
    ui_key(K_BACK); ui_key(K_BACK); frames(.1); row(1); row(0); shot("menu-5-kachel");
    row(2); check("Groesse geaendert", dash_find(&dash.p[dash.n - 1], "switch.beamer")->size == SZ_W);
    ui_key(K_BACK); ui_key(K_BACK); frames(.1); row(6);
    check("Loeschen fragt nach", dash.n == before + 1);
    row(6); check("geloescht", dash.n == before);
    { char a[32], c[32]; int i;                    /* sortieren */
      ui_key(K_MENU); frames(.1); menu_open(); frames(.1); row(1);
      strcpy(a, dash.p[0].title); strcpy(c, dash.p[1].title);
      for (i = 0; i <= 20; i++) { ui_pointer(880, 98 + 2 * 54 + 20 + i * 5, 1); ui_draw(&m, &s); }
      shot("ziehen"); ui_pointer(0, 0, 0); frames(.1);
      check("am Griff nach unten gezogen", !strcmp(dash.p[2].title, a) && !strcmp(dash.p[0].title, c) && menu_active());
      for (i = 0; i < 70; i++) { ui_pointer(300, 98 + 4 * 54 + 20, 1); ui_draw(&m, &s); usleep(8000); }
      for (i = 0; i <= 20; i++) { ui_pointer(300, 98 + 4 * 54 + 20 - i * 6, 1); ui_draw(&m, &s); }
      ui_pointer(0, 0, 0); frames(.1);
      check("lange druecken und zurueckziehen", !strcmp(dash.p[0].title, a) && !strcmp(dash.p[1].title, c));
      for (i = 0; i <= 200; i++) { ui_pointer(880, i < 10 ? 98 + 2 * 54 + 20 + i * 40 : 530, 1); ui_draw(&m, &s); }
      ui_pointer(0, 0, 0); frames(.1);
      check("ans Ende gezogen", !strcmp(dash.p[dash.n - 1].title, a) && dash.n == before); }
    ui_key(K_MENU); frames(.2);
    before = dash.n; check("Datei stimmt", dash_load(dp) == before);

    puts("-- Eigene Dashboards");
    check("geladen", dash_load(argv[1]) > 0);
    ui_reload(); ui_goto_page(0); frames(1);
    shot("w-1");
    tap(300, 180); tap(420, 180); frames(1);
    check("Tisch und Kugel an", st("light.tisch", "on") && st("light.kugel", "on"));
    tap(60, 290); tap(60, 290); tap(200, 290); frames(.1); shot("w-2-heizung"); frames(2);
    tap(200, 290); frames(2);
    check("Solltemperatur gesetzt", fabsf(en("climate.wohnzimmer")->b - 16) < .01f);
    tap(830, 220); frames(.3); shot("w-3-beamer"); tap(830, 220); frames(8);
    check("Beamer an, zweiter Tipp ignoriert", st("switch.beamer", "on"));
    tap(770, 420); frames(7); check("PS5 an", st("switch.playstation", "on"));
    tap(890, 420); frames(.3); shot("eingang");
    tap(770, 420); frames(.3); tap(890, 420); frames(8);
    check("Eingang: letzter Tipp gewinnt, nur einer an", st("switch.youtube", "on") && st("switch.playstation", "off"));
    tap(830, 220); frames(.3); check("Beamer fragt vor dem Ausschalten", st("switch.beamer", "on")); shot("w-4-nachfrage");
    tap(830, 220); frames(8); check("Beamer aus", st("switch.beamer", "off")); frames(1); check("Eingaenge mit aus", st("switch.youtube", "off"));
    tap(420, 480); frames(1); check("Alle aus", st("light.tisch", "off") && st("light.kugel", "off"));
    for (int i = 0; i <= 5; i++) { ui_pointer(700 - i * 70, 300, 1); ui_draw(&m, &s); }
    shot("wischen"); ui_pointer(0, 0, 0); frames(.6);
    check("Wischen: naechstes Dashboard", ui_page() == 1 && st("light.tisch", "off"));
    swipe(-1); check("Wischen zurueck", ui_page() == 0);
    swipe(-1); check("links ist Schluss", ui_page() == 0);
    ui_goto_page(page("Schlafzimmer")); frames(.5);
    { int x = 0, y = 280; for (x = 320; x < 640 && st("cover.rollo_schlafzimmer", "closed"); x += 30) { tap(x, y); frames(.5); } }
    shot("rollo"); frames(6); check("Rollo offen", st("cover.rollo_schlafzimmer", "open"));
    for (int i = 0; i < dash.n; i++) { snprintf(n, sizeof(n), "seite-%02d", i); ui_goto_page(i); frames(.4); shot(n); }
    lang_set(LANG_EN); check("englisches Beispiel", dash_load("examples/dashboards.en.txt") > 0); ui_reload(); ui_goto_page(0); frames(.8);
    tap(300, 180); tap(420, 280); frames(1);
    for (int i = 0; i < dash.n; i++) { snprintf(n, sizeof(n), "en-seite-%02d", i); ui_goto_page(i); frames(.4); shot(n); }
    lang_set(LANG_DE); dash_load(argv[1]); ui_reload();
    { Tile *t = &dash.p[page("Solar")].g[2].t[0]; char f[220]; snprintf(f, sizeof(f), "%s/g.txt", argv[2]);
      dash_save(f); dash_load(f); t = &dash.p[page("Solar")].g[2].t[0];
      check("Gauge uebersteht Speichern", t->gn == 3 && t->g[0] == -3500 && t->g[2] == 3500 && t->g[3] == 6000 && t->gc[2] == GC_RED); }
    ui_reload();
    puts("-- Szenen ueber input_select");
    { char f[220]; FILE *o; Tile *t; snprintf(f, sizeof(f), "%s/s.txt", argv[2]);
      o = fopen(f, "w");
      fputs("page = Test | sofa\ngroup = Lichtszenen\n"
            "tile = input_select.tablet=T1 @ input_select.aktive_szene=Relax | Relax | weather-sunset | T |\n"
            "tile = input_select.tablet=T2 @ input_select.aktive_szene=TV | TV | television | T |\n"
            "tile = input_select.kaputt=T3 @ input_select.aktive_szene=Essen | Essen | silverware-fork-knife | T |\n"
            "tile = ? | Hell | white-balance-sunny | T |\n"
            "tile = input_select.tablet=a\"b | Boese | | T |\n"
            "tile = light.tisch=an | Boese | | T |\n", o); fclose(o);
      check("Szenen: ungueltige abgelehnt", dash_load(f) == 1 && dash.p[0].g[0].n == 4);
      dash_save(f); dash_load(f); t = dash.p[0].g[0].t;
      check("Szenen: ueberstehen Speichern", dash.p[0].g[0].n == 4 && !strcmp(t[0].opt, "T1") && !strcmp(t[0].sid, "input_select.aktive_szene") && !strcmp(t[1].sopt, "TV"));
      ui_reload(); ui_goto_page(0); frames(1); shot("szenen-0");
      check("Szenen: noch keine aktiv", st("input_select.aktive_szene", "Verlassen"));
      tap(400, 180); frames(.1); shot("szenen-1"); frames(1.5);
      check("Szenen: Relax aktiv", st("input_select.aktive_szene", "Relax"));
      tap(540, 180); frames(1.5); shot("szenen-2");
      check("Szenen: TV aktiv", st("input_select.aktive_szene", "TV"));
      frames(3.5); check("Szenen: Taste wieder bereit, TV bleibt", st("input_select.tablet", "Bereit") && st("input_select.aktive_szene", "TV"));
      tap(400, 380); frames(10.5); shot("szenen-3");
      dash_load(argv[1]); ui_reload(); frames(.5); }
    puts("-- Kleine Gruppen stapeln");
    { char f[220]; FILE *o; snprintf(f, sizeof(f), "%s/b.txt", argv[2]);
      o = fopen(f, "w");
      fputs("page = Büro | desk\ngroup = Klima\ntile = sensor.a | Temp | | S |\ntile = sensor.b | Feuchte | | S |\n"
            "group = Beleuchtung\ntile = light.tisch | Tisch | | S |\ntile = light.kugel | Kugel | | S |\ntile = light.c | C | | S |\ntile = @alloff | | | S |\n"
            "group = Steckdosen\ntile = switch.a | A | | S |\ntile = switch.b | B | | S |\n"
            "group = Fenster & Türen\ntile = binary_sensor.a | Fenster | | S |\n"
            "group = Geräte\ntile = fan.a | Klimaanlage | | S |\ngroup = Werte\ntile = sensor.c | Leistung | | S |\n"
            "page = Gross | home\n", o);
      for (int g = 0; g < 6; g++) { fprintf(o, "group = G%d\n", g); for (int k = 0; k < 8; k++) fprintf(o, "tile = light.x%d%d | L%d | | S |\n", g, k, k); }
      fclose(o);
      check("geladen", dash_load(f) == 2); ui_reload(); ui_goto_page(0); frames(.6); shot("stapel-buero");
      check("Buero auf einem Bildschirm, Gross auf zwei", ui_screens() == 3);
      tap(200, 290 + 32); frames(1); check("gestapelte Kachel schaltet", st("light.tisch", "on")); shot("stapel-an"); tap(200, 290 + 32); frames(1);
      ui_goto_page(1); frames(.4); shot("stapel-gross");
      dash_load(argv[1]); ui_reload(); frames(.5); }
    puts("-- Server wird gestoppt"); fclose(fopen(argv[3], "w"));
    frames(6); check("Fehler erkannt", m.conn == CONN_ERROR); printf("     \"%s\"\n", m.error);
    ui_goto_page(0); tap(300, 180); frames(.1); shot("offline");
    ha_stop();
    printf("%d Fehler\n", fails);
    return fails != 0;
}
