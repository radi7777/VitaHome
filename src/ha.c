#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <curl/curl.h>
#include "ha.h"
#include "lang.h"
#include "util.h"

#define MAX_CMD   16
#define MAX_RESP  (512 * 1024)
#define MAX_BODY  (MAX_ENT * 100 + 2048)
#define ALL_EVERY 30.0            /* Sekunden zwischen Abfragen aller Seiten */

static Config cfg;
static int cfg_changed = 1;
static char act_url[200];         /* nur der Thread */

static Model model;
static int visible[MAX_ENT], nvisible;
static int list_gen;              /* zaehlt Aenderungen der Geraeteliste */
static int want_now;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  wake = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int running;

typedef struct { char path[64]; char *body; } Cmd;
static Cmd queue[MAX_CMD];
static int qlen;

CatItem *catalog;
int catalog_n;
static int cat_state;

static CURL *curl;
static struct curl_slist *headers;
static char *body_buf;

double mono_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

/* ---------------------------------------------------------------- Config */

int config_load(const char *path, Config *c)
{
    char line[700];
    FILE *f = fopen(path, "r");

    memset(c, 0, sizeof(*c));
    c->poll = 3;
    c->standby = 5;
    if (!f) return -1;
    while (fgets(line, sizeof(line), f)) {
        char *k = trim(line), *v = strchr(k, '=');
        if (!*k || *k == '#' || *k == ';' || !v) continue;
        *v++ = 0;
        k = trim(k);
        v = trim(v);
        if (!strcmp(k, "host")) copy_text(c->host, sizeof(c->host), v);
        else if (!strcmp(k, "token")) copy_text(c->token, sizeof(c->token), v);
        else if (!strcmp(k, "poll")) c->poll = atoi(v);
        else if (!strcmp(k, "standby")) c->standby = atoi(v);
        else if (!strcmp(k, "lang")) {
            for (int i = 0; i < LANG_COUNT; i++) if (!strcmp(v, lang_code[i])) c->lang = i;
        }
    }
    fclose(f);
    if (c->poll < 1) c->poll = 1;
    if (c->poll > 60) c->poll = 60;
    if (c->standby < 0) c->standby = 0;
    if (c->standby > 240) c->standby = 240;
    return 0;
}

int config_save(const char *path, const Config *c)
{
    FILE *f = fopen(path, "w");
    int bad;
    if (!f) return -1;
    fprintf(f, "# VitaHome\nhost = %s\ntoken = %s\npoll = %d\nlang = %s\nstandby = %d\n",
            c->host, c->token, c->poll, lang_code[c->lang], c->standby);
    bad = ferror(f);
    return fclose(f) || bad ? -1 : 0;
}

/* Nur im Thread: uebernimmt neue Zugangsdaten. */
static void apply_config(const Config *c)
{
    char auth[560];
    size_t n;
    int scheme = !strncmp(c->host, "http://", 7) || !strncmp(c->host, "https://", 8);

    snprintf(act_url, sizeof(act_url), "%s%s", scheme ? "" : "http://", c->host);
    n = strlen(act_url);
    while (n && act_url[n - 1] == '/') act_url[--n] = 0;
    curl_slist_free_all(headers);
    snprintf(auth, sizeof(auth), "Authorization: Bearer %s", c->token);
    headers = curl_slist_append(NULL, auth);
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Expect:");
}

/* ------------------------------------------------------------------ HTTP */

typedef struct { char *p; size_t len; } Buf;

static size_t on_data(char *d, size_t s, size_t n, void *u)
{
    Buf *b = u;
    n *= s;
    if (b->len + n >= MAX_RESP) return 0;
    memcpy(b->p + b->len, d, n);
    b->len += n;
    b->p[b->len] = 0;
    return n;
}

/* 0 = ok. timeout_ok: Die Anfrage ist raus, HA arbeitet noch daran - kein
 * Fehler (HA bricht Dienste nicht ab, wenn der Anrufer auflegt). */
static int post(const char *path, const char *body, char *resp, long secs,
                int timeout_ok, char *err, int errsize)
{
    char url[320];
    long status = 0;
    curl_off_t sent = 0;
    CURLcode rc;
    Buf b = { resp, 0 };

    resp[0] = 0;
    snprintf(url, sizeof(url), "%s%s", act_url, path);
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &b);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, secs);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
#ifdef __vita__
    curl_easy_setopt(curl, CURLOPT_CAINFO, "vs0:data/external/cert/CA_LIST.cer");
#endif
    rc = curl_easy_perform(curl);
    if (rc == CURLE_OPERATION_TIMEDOUT && timeout_ok) {
        curl_easy_getinfo(curl, CURLINFO_SIZE_UPLOAD_T, &sent);
        if (sent >= (curl_off_t)strlen(body)) return 0;
    }
    if (rc != CURLE_OK) {
        snprintf(err, errsize, "%s",
                 rc == CURLE_OPERATION_TIMEDOUT ? T("Home Assistant antwortet nicht") :
                 rc == CURLE_COULDNT_CONNECT    ? T("Home Assistant nicht erreichbar") :
                 rc == CURLE_SSL_CACERT_BADFILE ? T("https:// geht noch nicht, bitte http://") :
                 rc == CURLE_COULDNT_RESOLVE_HOST ? T("Adresse nicht gefunden") :
                 curl_easy_strerror(rc));
        return -1;
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if (status == 401) {
        snprintf(err, errsize, T("Token wird abgelehnt"));
        return -1;
    }
    if (status < 200 || status > 299) {
        snprintf(err, errsize, T("Home Assistant meldet Fehler %ld"), status);
        return -1;
    }
    return 0;
}

/* -------------------------------------------------------------- Abfragen */

static float num(const char *s)
{
    char *e;
    float v = strtof(s, &e);
    return e == s ? NO_VALUE : v;
}

static void set_error(int conn, const char *err)
{
    pthread_mutex_lock(&lock);
    model.conn = conn;
    copy_text(model.error, sizeof(model.error), err);
    pthread_mutex_unlock(&lock);
}

/* Wie beim Amiga-Client loest HA die Werte per Template selbst auf und liefert
 * fertige Zeilen. Das spart den JSON-Parser und haelt die Antwort klein. */
static int refresh(char *resp, int all)
{
    char err[96] = "", *line, *save = NULL;
    int n = 0, w, gen, got = 0;
    long long t = 0;

    w = snprintf(body_buf, MAX_BODY,
        "{\"template\":\"@|{{ (now().timestamp()"
        " + now().utcoffset().total_seconds()) | int }}"
        "{%% for e in [");
    pthread_mutex_lock(&lock);
    gen = list_gen;
    for (int i = 0; i < (all ? model.n : nvisible); i++) {
        const char *id = model.e[all ? i : visible[i]].id;
        w += snprintf(body_buf + w, MAX_BODY - w, "%s'%s'", n++ ? "," : "", id);
    }
    pthread_mutex_unlock(&lock);
    snprintf(body_buf + w, MAX_BODY - w,
        "] %%}\\n{{ e }}|"
        "{{ (states(e) if e.startswith('scene.') else"
        " (states[e].last_changed if states[e] else 0)) | as_timestamp(0) | int }}|"
        "{{ (state_attr(e,'friendly_name') or '') | replace('|','/') }}|"
        "{{ state_attr(e,'unit_of_measurement') or '' }}|"
        "{{ state_attr(e,'device_class') or '' }}|"
        "{%% if e.startswith('climate.') %%}{{ state_attr(e,'current_temperature') }}|"
        "{{ state_attr(e,'temperature') }}|{{ state_attr(e,'target_temp_step') }}"
        "{%% elif e.startswith('cover.') %%}{{ state_attr(e,'current_position') }}||"
        "{%% else %%}||{%% endif %%}|{{ states(e) }}{%% endfor %%}\"}");

    if (post("/api/template", body_buf, resp, 10, 0, err, sizeof(err))) {
        set_error(CONN_ERROR, err);
        return -1;
    }
    pthread_mutex_lock(&lock);
    for (line = strtok_r(resp, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *f[9];
        split(line, '|', f, 9);
        if (!strcmp(f[0], "@")) { t = atoll(f[1]); continue; }
        if (gen != list_gen) continue;          /* Liste wurde inzwischen geaendert */
        for (int i = 0; i < model.n; i++) {
            Entity *e = &model.e[i];
            if (strcmp(e->id, f[0])) continue;
            e->changed = atoll(f[1]);
            copy_text(e->name, sizeof(e->name), f[2]);
            copy_text(e->unit, sizeof(e->unit), f[3]);
            copy_text(e->dclass, sizeof(e->dclass), f[4]);
            e->a = num(f[5]);
            e->b = num(f[6]);
            e->step = num(f[7]);
            copy_text(e->state, sizeof(e->state), f[8]);
            got++;
            break;
        }
    }
    if (!t || (gen == list_gen && got < n)) {
        model.conn = CONN_ERROR;
        copy_text(model.error, sizeof(model.error), T("Unerwartete Antwort von Home Assistant"));
        pthread_mutex_unlock(&lock);
        return -1;
    }
    model.conn = CONN_OK;
    model.error[0] = 0;
    model.local_time = t;
    model.local_at = mono_now();
    pthread_mutex_unlock(&lock);
    return 0;
}

static void fetch_catalog(char *resp)
{
    static const char body[] =
        "{\"template\":\"@{% set sc = ['temperature','humidity','carbon_dioxide','power','energy',"
        "'battery','gas','water','monetary','illuminance','pm25','pressure'] %}"
        "{% set bc = ['door','window','opening','garage_door','motion','occupancy','moisture',"
        "'smoke','presence'] %}"
        "{% for s in states if (s.domain in ['light','switch','cover','climate','fan','lock',"
        "'scene','script','media_player','input_boolean','button','input_button']"
        " or (s.domain == 'sensor' and s.attributes.get('device_class') in sc)"
        " or (s.domain == 'binary_sensor' and s.attributes.get('device_class') in bc))"
        " and not is_hidden_entity(s.entity_id) %}"
        "\\n{{ s.entity_id }}|{{ s.name | replace('|','/') }}|{{ area_name(s.entity_id) or '' }}|"
        "{{ s.attributes.get('device_class') or '' }}{% endfor %}\"}";
    char err[96] = "", *line, *save = NULL;
    int n = 0, rc = post("/api/template", body, resp, 25, 0, err, sizeof(err));

    if (!rc && resp[0] != '@') rc = -1;
    if (!rc) {
        for (line = strtok_r(resp + 1, "\n", &save); line && n < MAX_CAT;
             line = strtok_r(NULL, "\n", &save)) {
            CatItem *c = &catalog[n];
            char *f[4];
            split(line, '|', f, 4);
            if (!strchr(f[0], '.') || strlen(f[0]) >= sizeof(c->id)) continue;
            strcpy(c->id, f[0]);
            copy_text(c->name, sizeof(c->name), trim(f[1]));
            copy_text(c->area, sizeof(c->area), f[2]);
            copy_text(c->dclass, sizeof(c->dclass), f[3]);
            n++;
        }
    }
    catalog_n = n;
    pthread_mutex_lock(&lock);
    cat_state = rc ? CAT_FAILED : CAT_READY;
    if (rc) copy_text(model.error, sizeof(model.error), err);
    pthread_mutex_unlock(&lock);
}

/* Im Leerlauf darf das WLAN laenger schlafen. */
#define POLL_IDLE 15
#define ALL_IDLE  120
static int idle;

static void *worker(void *arg)
{
    char *resp = malloc(MAX_RESP);
    double next = 0, next_all = 0, fast = 0;

    (void)arg;
    body_buf = malloc(MAX_BODY);
    while (resp && body_buf) {
        Cmd c;
        Config nc;
        int have = 0, want_cat, reconf = 0, setup, all;

        pthread_mutex_lock(&lock);
        while (running && !qlen && !cfg_changed && !want_now && cat_state != CAT_LOADING &&
               mono_now() < next) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 200 * 1000000L;
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&wake, &lock, &ts);
        }
        if (!running) { pthread_mutex_unlock(&lock); break; }
        if (cfg_changed) {
            nc = cfg;
            cfg_changed = 0;
            reconf = 1;
            next_all = 0;
            model.conn = cfg.host[0] && cfg.token[0] ? CONN_WAIT : CONN_SETUP;
            model.error[0] = 0;
        }
        setup = model.conn == CONN_SETUP;
        want_cat = cat_state == CAT_LOADING;
        if (setup && want_cat) { cat_state = CAT_FAILED; want_cat = 0; }
        if (qlen) {
            c = queue[0];
            memmove(queue, queue + 1, --qlen * sizeof(queue[0]));
            have = 1;
        }
        if (want_now == 2) next_all = 0;
        want_now = 0;
        pthread_mutex_unlock(&lock);

        if (reconf) apply_config(&nc);
        if (setup) {
            if (have) free(c.body);
            next = mono_now() + 1;
        } else if (have) {
            char err[96];
            if (post(c.path, c.body, resp, 5, 1, err, sizeof(err))) {
                pthread_mutex_lock(&lock);
                model.cmd_failed++;
                copy_text(model.cmd_error, sizeof(model.cmd_error), err);
                pthread_mutex_unlock(&lock);
            }
            free(c.body);
            next = 0;                  /* Ergebnis gleich nachlesen ... */
            fast = mono_now() + 20;    /* ... und eine Weile genau hinsehen */
        } else if (want_cat) {
            fetch_catalog(resp);
        } else {
            all = mono_now() >= next_all;
            if (!refresh(resp, all) && all) next_all = mono_now() + (idle ? ALL_IDLE : ALL_EVERY);
            next = mono_now() + (mono_now() < fast ? 1 : idle && cfg.poll < POLL_IDLE ? POLL_IDLE : cfg.poll);
        }
    }
    free(resp);
    free(body_buf);
    return NULL;
}

/* --------------------------------------------------------- Schnittstelle */

int ha_start(void)
{
    pthread_attr_t at;

    curl_global_init(CURL_GLOBAL_DEFAULT);
    curl = curl_easy_init();
    catalog = malloc(MAX_CAT * sizeof(CatItem));
    if (!curl || !catalog) return -1;
    running = 1;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 256 * 1024);
    if (pthread_create(&thread, &at, worker, NULL)) { running = 0; return -1; }
    return 0;
}

void ha_stop(void)
{
    if (!running) return;
    pthread_mutex_lock(&lock);
    running = 0;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    while (qlen) free(queue[--qlen].body);
    curl_easy_cleanup(curl);
    curl_slist_free_all(headers);
    curl_global_cleanup();
    free(catalog);
}

void ha_configure(const Config *c)
{
    pthread_mutex_lock(&lock);
    cfg = *c;
    cfg_changed = 1;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

void ha_set_entities(char (*ids)[96], int n)
{
    Entity *e = calloc(MAX_ENT, sizeof(Entity));
    if (!e) return;
    if (n > MAX_ENT) n = MAX_ENT;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < n; i++) {
        int j = 0;
        while (j < model.n && strcmp(model.e[j].id, ids[i])) j++;
        if (j < model.n) { e[i] = model.e[j]; continue; }   /* Werte behalten */
        strcpy(e[i].id, ids[i]);
        e[i].a = e[i].b = e[i].step = NO_VALUE;
    }
    memcpy(model.e, e, sizeof(model.e));
    model.n = n;
    nvisible = 0;
    list_gen++;
    want_now = 2;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    free(e);
}

void ha_set_idle(int on)
{
    pthread_mutex_lock(&lock);
    if (idle && !on) { want_now = 2; pthread_cond_signal(&wake); }
    idle = on;
    pthread_mutex_unlock(&lock);
}

void ha_set_visible(const int *idx, int n)
{
    pthread_mutex_lock(&lock);
    memcpy(visible, idx, n * sizeof(int));
    nvisible = n;
    if (!want_now) want_now = 1;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

void ha_snapshot(Model *m)
{
    pthread_mutex_lock(&lock);
    *m = model;
    pthread_mutex_unlock(&lock);
}

int ha_call(const char *service, const int *idx, int n, const char *extra)
{
    size_t cap = n * 100 + 128 + (extra ? strlen(extra) : 0);
    char *b = malloc(cap);
    int ok = -1, w;

    if (!b) return -1;
    pthread_mutex_lock(&lock);
    if (running && n > 0 && qlen < MAX_CMD) {
        w = snprintf(b, cap, "{\"entity_id\":[");
        for (int i = 0; i < n; i++)
            w += snprintf(b + w, cap - w, "%s\"%s\"", i ? "," : "", model.e[idx[i]].id);
        snprintf(b + w, cap - w, "]%s%s}", extra ? "," : "", extra ? extra : "");
        snprintf(queue[qlen].path, sizeof(queue[0].path), "/api/services/%s", service);
        queue[qlen++].body = b;
        ok = 0;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    if (ok) free(b);
    return ok;
}

void ha_catalog_request(void)
{
    pthread_mutex_lock(&lock);
    cat_state = CAT_LOADING;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

int ha_catalog_state(void)
{
    int s;
    pthread_mutex_lock(&lock);
    s = cat_state;
    pthread_mutex_unlock(&lock);
    return s;
}
