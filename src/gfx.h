/* Kleine Zeichenschicht. gfx_vita.c zeichnet mit vita2d, host/gfx_host.c in
 * einen Speicherpuffer - so laesst sich die Oberflaeche am Mac ansehen. */
#ifndef GFX_H
#define GFX_H

#define SCREEN_W 960
#define SCREEN_H 544

typedef unsigned int Color;
#define RGBA(r, g, b, a) \
    (((Color)(a) << 24) | ((Color)(b) << 16) | ((Color)(g) << 8) | (Color)(r))
#define ALPHA(c, a) (((c) & 0x00FFFFFFu) | ((Color)(a) << 24))

enum { F_REGULAR, F_MEDIUM, F_BOLD, F_COUNT };

int  gfx_init(const char *font_dir);      /* 0 = ok */
void gfx_exit(void);
void gfx_begin(Color clear);
void gfx_end(void);

/* Alphamaske als Textur; Rueckgabe ist eine Nummer, -1 bei Fehler. */
int  gfx_mask(int w, int h, const unsigned char *alpha);
void gfx_quad(int tex, float x, float y, float w, float h,
              float sx, float sy, float sw, float sh, Color c);
void gfx_fill(int x, int y, int w, int h, Color c);

void gfx_text(int font, int size, int x, int baseline, Color c, const char *s);
int  gfx_text_w(int font, int size, const char *s);

#endif
