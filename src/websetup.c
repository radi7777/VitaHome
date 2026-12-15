#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include "platform.h"
#include "lang.h"
#include "util.h"
#include "websetup.h"

#define MAX_WRONG 10

static pthread_t thread;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int running, have_new, listener = -1, wrong;
static char code[8];
static Config conf;

static int readable(int s, int ms)
{
    fd_set r;
    struct timeval tv = { ms / 1000, (ms % 1000) * 1000 };
    FD_ZERO(&r);
    FD_SET(s, &r);
    return select(s + 1, &r, NULL, NULL, &tv) > 0;
}

static void send_all(int s, const char *p)
{
    size_t n = strlen(p);
    while (n) {
        ssize_t w = send(s, p, n, 0);
        if (w <= 0) return;
        p += w;
        n -= w;
    }
}

/* Feld aus einem Formular (application/x-www-form-urlencoded) */
static void field(const char *body, const char *key, char *out, size_t size)
{
    size_t k = strlen(key), n = 0;
    out[0] = 0;
    while (body && *body) {
        if (!strncmp(body, key, k) && body[k] == '=') {
            for (body += k + 1; *body && *body != '&' && n < size - 1; body++) {
                char c = *body;
                if (c == '+') c = ' ';
                if (c == '%' && isxdigit((unsigned char)body[1]) && isxdigit((unsigned char)body[2])) {
                    char h[3] = { body[1], body[2], 0 };
                    c = (char)strtol(h, NULL, 16);
                    body += 2;
                }
                /* Steuerzeichen koennten die Konfigurationsdatei zerlegen. */
                if ((unsigned char)c > ' ') out[n++] = c;
            }
            out[n] = 0;
            return;
        }
        body = strchr(body, '&');
        if (body) body++;
    }
}

static void page(int s, const char *msg, int ok)
{
    static const char a[] =
        "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
        "Connection: close\r\n\r\n<!doctype html><meta name=viewport content='width=device-width'>"
        "<title>VitaHome</title><style>body{font:17px system-ui;background:#0d1016;color:#fff;"
        "max-width:30em;margin:2em auto;padding:0 1em}input,textarea,button{width:100%;box-sizing:"
        "border-box;font:inherit;padding:.7em;margin:.3em 0 1.1em;border-radius:10px;border:1px solid "
        "#303848;background:#1a202b;color:#fff}button{background:#fab828;color:#111;font-weight:600}"
        "small{color:#a0aaba}.m{color:#fab828}</style><h1>VitaHome</h1><p class=m>";
    char b[1400];
    snprintf(b, sizeof(b),
        "</p><form method=post>%s<input name=code inputmode=numeric autocomplete=off "
        "required>%s<input name=host required autocapitalize=off autocorrect=off "
        "placeholder='192.168.1.10:8123' title='%s' "
        "pattern='\\s*([Hh][Tt][Tt][Pp][Ss]:.*|([Hh][Tt][Tt][Pp]://)?[0-9]{1,3}([.][0-9]{1,3}){3}(:[0-9]{1,5})?(/.*)?)\\s*'>"
        "%s<textarea name=token rows=5 required></textarea><small>%s</small>"
        "<p><button>%s</button></form>",
        T("Code auf der Vita"), T("IP-Adresse von Home Assistant"),
        T("Bitte die IP-Adresse eingeben, z. B. 192.168.1.10:8123"), T("Zugriffstoken"),
        T("In Home Assistant: Profil &rarr; Sicherheit &rarr; Langlebige Zugriffstoken"),
        T("An die Vita senden"));
    send_all(s, a);
    send_all(s, msg);
    if (!ok) send_all(s, b);
}

static void serve(int s)
{
    static char buf[6000];
    size_t n = 0, want = 0;
    char *body = NULL;
    Config c;
    char cd[16];
    int bad;

    while (n < sizeof(buf) - 1 && readable(s, 3000)) {
        ssize_t r = recv(s, buf + n, sizeof(buf) - 1 - n, 0);
        if (r <= 0) break;
        n += r;
        buf[n] = 0;
        if (!body && (body = strstr(buf, "\r\n\r\n"))) {
            for (char *p = buf; p < body; p++)
                if (!strncasecmp(p, "\ncontent-length:", 16)) want = strtoul(p + 16, NULL, 10);
            body += 4;
        }
        if (body && n - (body - buf) >= want) break;
    }
    if (!body) return;
    if (strncmp(buf, "POST", 4)) { page(s, "", 0); return; }
    pthread_mutex_lock(&lock);
    c = conf;
    pthread_mutex_unlock(&lock);
    field(body, "code", cd, sizeof(cd));
    field(body, "host", c.host, sizeof(c.host));
    field(body, "token", c.token, sizeof(c.token));
    if (wrong >= MAX_WRONG) { page(s, T("Zu viele Versuche. Bitte auf der Vita neu öffnen."), 1); return; }
    if (strcmp(cd, code)) { wrong++; page(s, T("Der Code stimmt nicht."), 0); return; }
    if (!c.host[0] || !c.token[0]) { page(s, T("Adresse und Token werden gebraucht."), 0); return; }
    bad = ip_address(c.host, c.host, sizeof(c.host));
    if (bad) {
        page(s, bad == IP_HTTPS ? T("https:// geht noch nicht, bitte http:// nehmen, z. B. 192.168.1.10:8123")
                                : T("Bitte die IP-Adresse eingeben, z. B. 192.168.1.10:8123"), 0);
        return;
    }
    pthread_mutex_lock(&lock);
    conf = c;
    have_new = 1;
    pthread_mutex_unlock(&lock);
    page(s, T("Gesendet. Weiter geht es auf der Vita."), 1);
}

static void *worker(void *arg)
{
    (void)arg;
    while (running) {
        int s;
        if (!readable(listener, 250)) continue;
        s = accept(listener, NULL, NULL);
        if (s < 0) continue;
        serve(s);
        shutdown(s, SHUT_WR);
        close(s);
    }
    return NULL;
}

int web_start(const Config *current)
{
    struct sockaddr_in a;
    int on = 1;
    pthread_attr_t at;

    if (running) return 0;
    conf = *current;
    have_new = wrong = 0;
    snprintf(code, sizeof(code), "%06u", plat_random() % 1000000);
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) return -1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(WEB_PORT);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    running = 1;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 128 * 1024);
    if (bind(listener, (struct sockaddr *)&a, sizeof(a)) || listen(listener, 4) ||
        pthread_create(&thread, &at, worker, NULL)) {
        running = 0;
        close(listener);
        return -1;
    }
    return 0;
}

void web_stop(void)
{
    if (!running) return;
    running = 0;
    pthread_join(thread, NULL);
    close(listener);
}

const char *web_code(void) { return code; }

int web_poll(Config *c)
{
    int r;
    pthread_mutex_lock(&lock);
    r = have_new;
    have_new = 0;
    if (r) *c = conf;
    pthread_mutex_unlock(&lock);
    return r;
}
