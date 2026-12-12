#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ICONS_DATA
#include "draw.h"
#include "util.h"

#define RAD 12
static int tx_icons, tx_fill, tx_line, tx_line2, tx_glow, tx_soft;
static int tx_circle[3];
static const int circle_d[3] = { 34, 46, 56 };
/* Alle Symbole in einer Textur: 1024 breit, je Groesse ein Streifen. */
#define ATLAS_W 1024
#define ATLAS_H 512
static short ic_x[3][IC_COUNT], ic_y[3][IC_COUNT];

static float rr_dist(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - hw + r, qy = fabsf(py - cy) - hh + r;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float in = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* mode 0 = Flaeche, >0 = Rand dieser Breite, -1 = Schein nach aussen */
static int make_rr(int size, float inset, float r, float mode)
{
    unsigned char *a = malloc(size * size);
    int id;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float d = rr_dist(x + .5f, y + .5f, size / 2.f, size / 2.f,
                              size / 2.f - inset, size / 2.f - inset, r);
            float v = clamp01(.5f - d);
            if (mode > 0) v -= clamp01(.5f - d - mode);
            if (mode < 0) { float g = clamp01(1 - d / inset); v = d > 0 ? g * g : 1; }
            a[y * size + x] = (unsigned char)(v * 255 + .5f);
        }
    id = gfx_mask(size, size, a);
    free(a);
    return id;
}

static void icons_init(void)
{
    const unsigned char *px[3] = { icon_px22[0], icon_px28[0], icon_px36[0] };
    unsigned char *a = calloc(ATLAS_W, ATLAS_H);
    int x = 1, y = 1;

    for (int s = 0; s < 3; s++) {
        int d = icon_size[s];
        for (int i = 0; i < IC_COUNT; i++) {
            if (x + d + 1 > ATLAS_W) { x = 1; y += d + 2; }
            for (int r = 0; r < d; r++)
                memcpy(a + (y + r) * ATLAS_W + x, px[s] + (i * d + r) * d, d);
            ic_x[s][i] = (short)x;
            ic_y[s][i] = (short)y;
            x += d + 2;
        }
        x = 1;
        y += d + 2;
    }
    tx_icons = gfx_mask(ATLAS_W, ATLAS_H, a);
    free(a);
}

void draw_init(void)
{
    unsigned char *a = malloc(96 * 96);

    icons_init();
    tx_fill  = make_rr(48, 0, RAD, 0);
    tx_line  = make_rr(48, 0, RAD, 1);
    tx_line2 = make_rr(48, 0, RAD, 2);
    tx_glow  = make_rr(72, 12, RAD, -1);
    for (int i = 0; i < 3; i++)
        tx_circle[i] = make_rr(circle_d[i] + 2, 1, circle_d[i] / 2.f, 0);
    for (int y = 0; y < 96; y++)
        for (int x = 0; x < 96; x++) {
            float g = clamp01(1 - hypotf(x - 47.5f, y - 47.5f) / 48);
            a[y * 96 + x] = (unsigned char)(g * g * 255);
        }
    tx_soft = gfx_mask(96, 96, a);
    free(a);
}

static void nine(int tex, int size, int c, int x, int y, int w, int h, Color col)
{
    float m = size - 2 * c;
    float dx[3] = { x, x + c, x + w - c }, dw[3] = { c, w - 2 * c, c };
    float dy[3] = { y, y + c, y + h - c }, dh[3] = { c, h - 2 * c, c };
    float s[3] = { 0, c, size - c }, sw[3] = { c, m, c };
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (dw[i] > 0 && dh[j] > 0)
                gfx_quad(tex, dx[i], dy[j], dw[i], dh[j], s[i], s[j], sw[i], sw[j], col);
}

void d_round(int x, int y, int w, int h, Color c)
{
    nine(tx_fill, 48, h < 32 ? h / 2 : 16, x, y, w, h, c);
}

void d_frame(int x, int y, int w, int h, int width, Color c)
{
    nine(width > 1 ? tx_line2 : tx_line, 48, h < 32 ? h / 2 : 16, x, y, w, h, c);
}

void d_glow(int x, int y, int w, int h, Color c)
{
    nine(tx_glow, 72, 28, x - 12, y - 12, w + 24, h + 24, c);
}

void d_card(int x, int y, int w, int h, Color fill, Color line)
{
    d_round(x, y, w, h, fill);
    d_frame(x, y, w, h, 1, line);
}

void d_dot(float x, float y, float size, Color c)
{
    gfx_quad(tx_circle[0], x, y, size, size, 0, 0, 36, 36, c);
}

void d_icon(int ic, int size, int cx, int cy, Color c)
{
    int s = icon_size[size];
    if (ic < 0 || ic >= IC_COUNT) ic = IC_HELP_CIRCLE_OUTLINE;
    gfx_quad(tx_icons, cx - s / 2, cy - s / 2, s, s, ic_x[size][ic], ic_y[size][ic], s, s, c);
}

void d_badge(int ic, int size, int cx, int cy, Color c, int lit)
{
    int d = circle_d[size] + 2;
    if (lit) {
        float g = d * 1.9f;
        gfx_quad(tx_soft, cx - g / 2, cy - g / 2, g, g, 0, 0, 96, 96, ALPHA(c, 70));
    }
    gfx_quad(tx_circle[size], cx - d / 2, cy - d / 2, d, d, 0, 0, d, d, ALPHA(c, lit ? 70 : 30));
    d_icon(ic, size, cx, cy, c);
}

void d_pill(int cx, int y, Color c, const char *s)
{
    int w = gfx_text_w(F_MEDIUM, 14, s) + 36;
    nine(tx_fill, 48, 12, cx - w / 2, y, w, 24, ALPHA(c, 38));
    nine(tx_line, 48, 12, cx - w / 2, y, w, 24, ALPHA(c, 110));
    d_dot(cx - w / 2 + 12, y + 9, 7, c);
    gfx_text(F_MEDIUM, 14, cx - w / 2 + 25, y + 17, c, s);
}

void d_text(int font, int size, int x, int y, int align, int maxw, Color c, const char *s)
{
    char b[200];
    int w = gfx_text_w(font, size, s);

    if (w > maxw) {
        size_t n = strlen(s);
        /* Erst schaetzen, dann zeichenweise kuerzen. */
        n = n * maxw / w + 2;
        if (n > sizeof(b) - 4) n = sizeof(b) - 4;
        do {
            copy_text(b, n + 1, s);
            n = strlen(b);
            while (n && b[n - 1] == ' ') b[--n] = 0;
            strcpy(b + n, "…");
            w = gfx_text_w(font, size, b);
        } while (n-- > 1 && w > maxw);
        s = b;
    }
    gfx_text(font, size, align == 0 ? x : align == 1 ? x - w / 2 : x - w, y, c, s);
}
