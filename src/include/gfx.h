/* src/include/gfx.h - 2D drawing on a canvas of 32-bit pixels (Day 35).
 *
 * A CANVAS is any rectangle of pixels in memory: the screen, an off-
 * screen back buffer, a window's contents. Every function CLIPS to the
 * canvas's clip rectangle, so callers may draw partly (or wholly) outside
 * it without corrupting memory - the most important property a graphics
 * library has.
 *
 * Colours are 0x00RRGGBB, what the framebuffer stores. */
#ifndef PAULOS_GFX_H
#define PAULOS_GFX_H

#include <stdint.h>

struct rect { int x, y, w, h; };

struct canvas {
    uint32_t   *px;           /* pixel (x, y) = px[y * pitch + x]    */
    int         w, h, pitch;
    struct rect clip;         /* drawing is limited to this          */
    struct rect bounds;       /* ...and clip can never leave this    */
};

#define RGB(r, g, b) ((uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))

void canvas_init(struct canvas *c, uint32_t *px, int w, int h, int pitch);
void gfx_set_clip(struct canvas *c, int x, int y, int w, int h);  /* intersected with the canvas */
void gfx_reset_clip(struct canvas *c);
/* Day 37: a canvas for a part of another one: (0, 0) is (x, y) of the
 * parent, drawing stays inside the parent's bounds AND the w x h area. */
void canvas_sub(struct canvas *sub, const struct canvas *parent, int x, int y, int w, int h);

/* Day 37: sine and cosine of whole degrees, times 1024 (no floats). */
int gfx_sin(int degrees);
int gfx_cos(int degrees);

/* colour maths */
uint32_t gfx_blend(uint32_t dst, uint32_t src, unsigned alpha);   /* alpha 0..255 */
uint32_t gfx_mix(uint32_t a, uint32_t b, unsigned t, unsigned max); /* a..b at t/max */
uint32_t gfx_lighten(uint32_t c, int amount);                     /* +/- per channel */

/* shapes */
void gfx_pixel(struct canvas *c, int x, int y, uint32_t color);
uint32_t gfx_get(const struct canvas *c, int x, int y);
void gfx_fill(struct canvas *c, int x, int y, int w, int h, uint32_t color);
void gfx_fill_alpha(struct canvas *c, int x, int y, int w, int h, uint32_t color, unsigned alpha);
void gfx_rect(struct canvas *c, int x, int y, int w, int h, uint32_t color);
void gfx_hline(struct canvas *c, int x, int y, int w, uint32_t color);
void gfx_vline(struct canvas *c, int x, int y, int h, uint32_t color);
void gfx_line(struct canvas *c, int x0, int y0, int x1, int y1, uint32_t color);
void gfx_thick_line(struct canvas *c, int x0, int y0, int x1, int y1, int width, uint32_t color);
void gfx_circle(struct canvas *c, int cx, int cy, int r, uint32_t color);
void gfx_fill_circle(struct canvas *c, int cx, int cy, int r, uint32_t color);
void gfx_fill_circle_alpha(struct canvas *c, int cx, int cy, int r, uint32_t color, unsigned alpha);
void gfx_round_rect(struct canvas *c, int x, int y, int w, int h, int r, uint32_t color);
void gfx_round_rect_outline(struct canvas *c, int x, int y, int w, int h, int r, uint32_t color);
void gfx_round_gradient(struct canvas *c, int x, int y, int w, int h, int r,
                        uint32_t top, uint32_t bottom);
void gfx_gradient(struct canvas *c, int x, int y, int w, int h, uint32_t top, uint32_t bottom);
void gfx_shadow(struct canvas *c, int x, int y, int w, int h, int size);  /* soft drop shadow */

/* text with the 8x16 VGA font (set once with gfx_set_font) */
#define GFX_FONT_W 8
#define GFX_FONT_H 16
void gfx_set_font(const uint8_t *font);
int  gfx_text(struct canvas *c, int x, int y, const char *s, uint32_t color);      /* returns width */
int  gfx_text_bold(struct canvas *c, int x, int y, const char *s, uint32_t color);
int  gfx_text_scaled(struct canvas *c, int x, int y, const char *s, uint32_t color, int scale);
int  gfx_text_width(const char *s);
void gfx_char(struct canvas *c, int x, int y, unsigned char ch, uint32_t color);

/* copy a whole canvas (or a part of one) onto another */
void gfx_blit(struct canvas *dst, int x, int y, const struct canvas *src);
void gfx_copy_rect(struct canvas *dst, const struct canvas *src, int x, int y, int w, int h);

#endif
