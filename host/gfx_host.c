/* Zeichnet in den Speicher statt auf die Vita - nur fuer Vorschau und Test. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include "../src/gfx.h"

unsigned char fb[SCREEN_H][SCREEN_W][3];
static struct { int w, h; unsigned char *a; } tex[64];
static int ntex;
static FT_Library ft;
static FT_Face face[F_COUNT];

static void px(int x, int y, Color c, float cov)
{
    float a = cov * (c >> 24) / 255.f;
    if (x < 0 || y < 0 || x >= SCREEN_W || y >= SCREEN_H) return;
    for (int i = 0; i < 3; i++)
        fb[y][x][i] = fb[y][x][i] * (1 - a) + ((c >> (8 * i)) & 255) * a + .5f;
}
int gfx_init(const char *dir)
{
    static const char *n[] = { "Regular", "Medium", "Bold" };
    char p[256];
    FT_Init_FreeType(&ft);
    for (int i = 0; i < F_COUNT; i++) {
        snprintf(p, sizeof(p), "%s/Inter-%s.ttf", dir, n[i]);
        if (FT_New_Face(ft, p, 0, &face[i])) return -1;
    }
    return 0;
}
void gfx_exit(void) {}
void gfx_begin(Color c) { gfx_fill(0, 0, SCREEN_W, SCREEN_H, c); }
void gfx_end(void) {}
int gfx_mask(int w, int h, const unsigned char *a)
{
    tex[ntex].w = w; tex[ntex].h = h;
    tex[ntex].a = malloc(w * h); memcpy(tex[ntex].a, a, w * h);
    return ntex++;
}
void gfx_quad(int id, float x, float y, float w, float h, float sx, float sy, float sw, float sh, Color c)
{
    if (id < 0) return;
    for (int j = (int)y; j < y + h; j++) for (int i = (int)x; i < x + w; i++) {
        float u = (i + .5f - x) * sw / w + sx - .5f, v = (j + .5f - y) * sh / h + sy - .5f, s = 0;
        int u0 = u < 0 ? -1 : (int)u, v0 = v < 0 ? -1 : (int)v;
        if (i + .5f < x || j + .5f < y || i + .5f > x + w || j + .5f > y + h) continue;
        for (int k = 0; k < 4; k++) {
            int a = u0 + (k & 1), b = v0 + (k >> 1);
            float fu = u - u0, fv = v - v0;
            int ca = a < 0 ? 0 : a >= tex[id].w ? tex[id].w - 1 : a;
            int cb = b < 0 ? 0 : b >= tex[id].h ? tex[id].h - 1 : b;
            s += tex[id].a[cb * tex[id].w + ca] * ((k & 1) ? fu : 1 - fu) * ((k >> 1) ? fv : 1 - fv);
        }
        px(i, j, c, s / 255);
    }
}
void gfx_fill(int x, int y, int w, int h, Color c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) px(i, j, c, 1);
}
static int run(int f, int size, int x, int y, Color c, const char *s, int draw)
{
    int x0 = x;
    FT_Set_Pixel_Sizes(face[f], 0, size);
    while (*s) {
        unsigned char b = *s++;
        unsigned cp = b; int n = b >= 0xE0 ? 2 : b >= 0xC0 ? 1 : 0;
        if (n) cp = b & (n == 2 ? 0x0F : 0x1F);
        while (n--) cp = cp << 6 | (*s++ & 0x3F);
        FT_Load_Char(face[f], cp, FT_LOAD_RENDER);
        FT_GlyphSlot g = face[f]->glyph;
        if (draw) for (unsigned j = 0; j < g->bitmap.rows; j++) for (unsigned i = 0; i < g->bitmap.width; i++)
            px(x + g->bitmap_left + i, y - g->bitmap_top + j, c, g->bitmap.buffer[j * g->bitmap.pitch + i] / 255.f);
        x += g->advance.x >> 6;
    }
    return x - x0;
}
void gfx_text(int f, int size, int x, int y, Color c, const char *s) { run(f, size, x, y, c, s, 1); }
int gfx_text_w(int f, int size, const char *s) { return run(f, size, 0, 0, 0, s, 0); }
