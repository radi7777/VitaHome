/* Gemeinsame Grundformen fuer Dashboard und Einstellungen. */
#ifndef DRAW_H
#define DRAW_H
#include "gfx.h"
#include "icons.h"

#define BG      RGBA(13, 16, 22, 255)
#define HEAD    RGBA(18, 22, 31, 255)
#define CARD    RGBA(26, 32, 43, 255)
#define CARD2   RGBA(40, 48, 63, 255)
#define BORDER  RGBA(48, 56, 72, 255)
#define WHITE   RGBA(255, 255, 255, 255)
#define SUB     RGBA(160, 170, 186, 255)
#define FAINT   RGBA(104, 113, 130, 255)
#define AMBER   RGBA(250, 184, 40, 255)
#define CYAN    RGBA(72, 210, 245, 255)
#define GREEN   RGBA(88, 214, 116, 255)
#define RED     RGBA(248, 100, 92, 255)

void draw_init(void);
void d_round(int x, int y, int w, int h, Color c);            /* gefuellt, Radius 12 */
void d_frame(int x, int y, int w, int h, int width, Color c); /* width 1 oder 2 */
void d_glow(int x, int y, int w, int h, Color c);
void d_card(int x, int y, int w, int h, Color fill, Color line);
void d_dot(float x, float y, float size, Color c);
void d_icon(int ic, int size, int cx, int cy, Color c);       /* size 0..2 */
void d_badge(int ic, int size, int cx, int cy, Color c, int lit);
void d_pill(int cx, int y, Color c, const char *s);
/* Schreibt s und kuerzt mit "..." auf maxw. align: 0 links, 1 mittig, 2 rechts */
void d_text(int font, int size, int x, int y, int align, int maxw, Color c, const char *s);
#endif
