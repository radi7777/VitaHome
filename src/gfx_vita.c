#include <stdio.h>
#include <string.h>
#include <vita2d.h>
#include "gfx.h"

#define MAX_TEX 64
static vita2d_texture *tex[MAX_TEX];
static int ntex;
/* vita2d merkt sich jedes Zeichen nur in der zuerst benutzten Groesse und
 * skaliert es danach - das wird unscharf. Darum ein Font je Schnitt und Groesse. */
#define MAX_SIZE 32
static char font_path[F_COUNT][128];
static vita2d_font *fonts[F_COUNT][MAX_SIZE];

static vita2d_font *font_for(int f, int size)
{
    if (size >= MAX_SIZE) size = MAX_SIZE - 1;
    if (!fonts[f][size]) fonts[f][size] = vita2d_load_font_file(font_path[f]);
    return fonts[f][size];
}

int gfx_init(const char *dir)
{
    static const char *names[F_COUNT] = { "Regular", "Medium", "Bold" };

    vita2d_init();
    vita2d_set_vblank_wait(1);
    for (int i = 0; i < F_COUNT; i++) {
        snprintf(font_path[i], sizeof(font_path[i]), "%s/Inter-%s.ttf", dir, names[i]);
        if (!font_for(i, 14)) return -1;
    }
    return 0;
}

void gfx_exit(void)
{
    vita2d_wait_rendering_done();
    for (int i = 0; i < ntex; i++) vita2d_free_texture(tex[i]);
    for (int i = 0; i < F_COUNT; i++)
        for (int j = 0; j < MAX_SIZE; j++)
            if (fonts[i][j]) vita2d_free_font(fonts[i][j]);
    vita2d_fini();
}

void gfx_begin(Color clear)
{
    vita2d_start_drawing();
    vita2d_set_clear_color(clear);
    vita2d_clear_screen();
}

void gfx_end(void)
{
    vita2d_end_drawing();
    vita2d_common_dialog_update();
    vita2d_swap_buffers();
}

int gfx_mask(int w, int h, const unsigned char *alpha)
{
    vita2d_texture *t;
    unsigned char *p;
    unsigned int stride;

    if (ntex >= MAX_TEX) return -1;
    /* R111: RGB fest weiss, Alpha aus der Maske - die Farbe kommt beim Zeichnen. */
    t = vita2d_create_empty_texture_format(w, h, SCE_GXM_TEXTURE_FORMAT_U8_R111);
    if (!t) return -1;
    vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_LINEAR,
                               SCE_GXM_TEXTURE_FILTER_LINEAR);
    p = vita2d_texture_get_datap(t);
    stride = vita2d_texture_get_stride(t);
    for (int y = 0; y < h; y++) memcpy(p + y * stride, alpha + y * w, w);
    tex[ntex] = t;
    return ntex++;
}

void gfx_quad(int id, float x, float y, float w, float h,
              float sx, float sy, float sw, float sh, Color c)
{
    if (id < 0) return;
    vita2d_draw_texture_tint_part_scale(tex[id], x, y, sx, sy, sw, sh,
                                        w / sw, h / sh, c);
}

void gfx_fill(int x, int y, int w, int h, Color c)
{
    vita2d_draw_rectangle(x, y, w, h, c);
}

void gfx_text(int f, int size, int x, int y, Color c, const char *s)
{
    vita2d_font *fn = font_for(f, size);
    if (fn) vita2d_font_draw_text(fn, x, y, c, size, s);
}

int gfx_text_w(int f, int size, const char *s)
{
    vita2d_font *fn = font_for(f, size);
    return fn ? vita2d_font_text_width(fn, size, s) : 0;
}
