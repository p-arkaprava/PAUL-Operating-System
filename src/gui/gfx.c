/* src/gui/gfx.c - the 2D drawing library (Day 35). See gfx.h.
 *
 * Everything funnels into a few clipped primitives: gfx_fill (rectangles,
 * and so horizontal spans) and gfx_pixel. Circles and rounded rectangles
 * are built from horizontal spans, which is much faster than plotting
 * every pixel separately. */
#include <stddef.h>
#include "gfx.h"
#include "string.h"

static const uint8_t *font;

void gfx_set_font(const uint8_t *f)
{
    font = f;
}

void canvas_init(struct canvas *c, uint32_t *px, int w, int h, int pitch)
{
    c->px = px;
    c->w = w;
    c->h = h;
    c->pitch = pitch;
    c->bounds.x = c->bounds.y = 0;
    c->bounds.w = w;
    c->bounds.h = h;
    gfx_reset_clip(c);
}

void canvas_sub(struct canvas *sub, const struct canvas *parent, int x, int y, int w, int h)
{
    /* (0,0) of the sub-canvas is (x,y) of the parent. px may point
     * outside the parent's pixels if x or y is negative - that is fine,
     * because the bounds below keep every access inside them. */
    sub->px = parent->px + y * parent->pitch + x;
    sub->w = w;
    sub->h = h;
    sub->pitch = parent->pitch;
    /* the parent's CLIP, moved into our coordinates, cut to w x h */
    int x0 = parent->clip.x - x, y0 = parent->clip.y - y;
    int x1 = x0 + parent->clip.w, y1 = y0 + parent->clip.h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    sub->bounds.x = x0;
    sub->bounds.y = y0;
    sub->bounds.w = x1 > x0 ? x1 - x0 : 0;
    sub->bounds.h = y1 > y0 ? y1 - y0 : 0;
    sub->clip = sub->bounds;
}

static const short sin_table[91] = { 0, 18, 36, 54, 71, 89, 107, 125, 143, 160, 178, 195, 213, 230, 248, 265, 282, 299, 316, 333, 350, 367, 384, 400, 416, 433, 449, 465, 481, 496, 512, 527, 543, 558, 573, 587, 602, 616, 630, 644, 658, 672, 685, 698, 711, 724, 737, 749, 761, 773, 784, 796, 807, 818, 828, 839, 849, 859, 868, 878, 887, 896, 904, 912, 920, 928, 935, 943, 949, 956, 962, 968, 974, 979, 984, 989, 994, 998, 1002, 1005, 1008, 1011, 1014, 1016, 1018, 1020, 1022, 1023, 1023, 1024, 1024 };

int gfx_sin(int d)
{
    d %= 360;
    if (d < 0)
        d += 360;
    if (d <= 90)  return sin_table[d];
    if (d <= 180) return sin_table[180 - d];
    if (d <= 270) return -sin_table[d - 180];
    return -sin_table[360 - d];
}

int gfx_cos(int d)
{
    return gfx_sin(d + 90);
}

void gfx_reset_clip(struct canvas *c)
{
    c->clip = c->bounds;
}

void gfx_set_clip(struct canvas *c, int x, int y, int w, int h)
{
    int x1 = x + w, y1 = y + h;
    int bx1 = c->bounds.x + c->bounds.w, by1 = c->bounds.y + c->bounds.h;
    if (x < c->bounds.x) x = c->bounds.x;
    if (y < c->bounds.y) y = c->bounds.y;
    if (x1 > bx1) x1 = bx1;
    if (y1 > by1) y1 = by1;
    c->clip.x = x;
    c->clip.y = y;
    c->clip.w = x1 > x ? x1 - x : 0;
    c->clip.h = y1 > y ? y1 - y : 0;
}

/* Cut (x, y, w, h) down to the clip rectangle. 0 = nothing left. */
static int clip(const struct canvas *c, int *x, int *y, int *w, int *h)
{
    int x0 = *x, y0 = *y, x1 = *x + *w, y1 = *y + *h;
    int cx1 = c->clip.x + c->clip.w, cy1 = c->clip.y + c->clip.h;
    if (x0 < c->clip.x) x0 = c->clip.x;
    if (y0 < c->clip.y) y0 = c->clip.y;
    if (x1 > cx1) x1 = cx1;
    if (y1 > cy1) y1 = cy1;
    if (x1 <= x0 || y1 <= y0)
        return 0;
    *x = x0; *y = y0; *w = x1 - x0; *h = y1 - y0;
    return 1;
}

/* ---- colour maths ----------------------------------------------------------
 * Blending: result = src * a + dst * (1 - a), per channel. With a in
 * 0..255 the division by 255 is approximated by (v + 1 + (v >> 8)) >> 8,
 * exact for every 8-bit product. Red and blue are blended TOGETHER in one
 * 32-bit multiply (0x00FF00FF mask), green alone: two multiplies, not three. */
uint32_t gfx_blend(uint32_t dst, uint32_t src, unsigned a)
{
    if (a >= 255) return src;
    if (a == 0)   return dst;
    uint32_t rb = (src & 0xFF00FF) * a + (dst & 0xFF00FF) * (255 - a);
    uint32_t g  = (src & 0x00FF00) * a + (dst & 0x00FF00) * (255 - a);
    rb = (rb + 0x010001 + ((rb >> 8) & 0xFF00FF)) >> 8;
    g  = (g + 0x000100 + ((g >> 8) & 0x00FF00)) >> 8;
    return (rb & 0xFF00FF) | (g & 0x00FF00);
}

uint32_t gfx_mix(uint32_t a, uint32_t b, unsigned t, unsigned max)
{
    if (max == 0)
        return a;
    if (t > max)
        t = max;
    return gfx_blend(a, b, t * 255 / max);
}

static int clamp255(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

uint32_t gfx_lighten(uint32_t c, int d)
{
    return RGB(clamp255((int)(c >> 16 & 0xFF) + d), clamp255((int)(c >> 8 & 0xFF) + d),
               clamp255((int)(c & 0xFF) + d));
}

/* ---- basic shapes ------------------------------------------------------------ */
void gfx_pixel(struct canvas *c, int x, int y, uint32_t color)
{
    if (x >= c->clip.x && y >= c->clip.y && x < c->clip.x + c->clip.w &&
        y < c->clip.y + c->clip.h)
        c->px[y * c->pitch + x] = color;
}

uint32_t gfx_get(const struct canvas *c, int x, int y)
{
    if (x < c->bounds.x || y < c->bounds.y || x >= c->bounds.x + c->bounds.w ||
        y >= c->bounds.y + c->bounds.h)
        return 0;
    return c->px[y * c->pitch + x];
}

void gfx_fill(struct canvas *c, int x, int y, int w, int h, uint32_t color)
{
    if (!clip(c, &x, &y, &w, &h))
        return;
    for (int j = 0; j < h; j++) {
        uint32_t *row = c->px + (y + j) * c->pitch + x;
        for (int i = 0; i < w; i++)
            row[i] = color;
    }
}

void gfx_fill_alpha(struct canvas *c, int x, int y, int w, int h, uint32_t color,
                    unsigned alpha)
{
    if (!clip(c, &x, &y, &w, &h))
        return;
    for (int j = 0; j < h; j++) {
        uint32_t *row = c->px + (y + j) * c->pitch + x;
        for (int i = 0; i < w; i++)
            row[i] = gfx_blend(row[i], color, alpha);
    }
}

void gfx_hline(struct canvas *c, int x, int y, int w, uint32_t color)
{
    gfx_fill(c, x, y, w, 1, color);
}

void gfx_vline(struct canvas *c, int x, int y, int h, uint32_t color)
{
    gfx_fill(c, x, y, 1, h, color);
}

void gfx_rect(struct canvas *c, int x, int y, int w, int h, uint32_t color)
{
    if (w <= 0 || h <= 0)
        return;
    gfx_hline(c, x, y, w, color);
    gfx_hline(c, x, y + h - 1, w, color);
    gfx_vline(c, x, y + 1, h - 2, color);
    gfx_vline(c, x + w - 1, y + 1, h - 2, color);
}

/* Bresenham (1962): step along the longer axis one pixel at a time and
 * keep an integer error term for the other - no division, no floats. */
void gfx_line(struct canvas *c, int x0, int y0, int x1, int y1, uint32_t color)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;                       /* dy is negative here */
    for (;;) {
        gfx_pixel(c, x0, y0, color);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_thick_line(struct canvas *c, int x0, int y0, int x1, int y1, int width,
                    uint32_t color)
{
    int r = width / 2;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int steps = dx > dy ? dx : dy;
    if (steps == 0)
        steps = 1;
    for (int i = 0; i <= steps; i++)         /* a disc at every step */
        gfx_fill_circle(c, x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps,
                        r, color);
}

/* Midpoint circle: walk one octant, mirror it 8 ways. */
void gfx_circle(struct canvas *c, int cx, int cy, int r, uint32_t color)
{
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        gfx_pixel(c, cx + x, cy + y, color); gfx_pixel(c, cx - x, cy + y, color);
        gfx_pixel(c, cx + x, cy - y, color); gfx_pixel(c, cx - x, cy - y, color);
        gfx_pixel(c, cx + y, cy + x, color); gfx_pixel(c, cx - y, cy + x, color);
        gfx_pixel(c, cx + y, cy - x, color); gfx_pixel(c, cx - y, cy - x, color);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

/* Filled: for every row, the span is 2*sqrt(r^2 - dy^2) wide; we find the
 * half-width incrementally instead of calling sqrt. */
void gfx_fill_circle(struct canvas *c, int cx, int cy, int r, uint32_t color)
{
    if (r <= 0) {
        gfx_pixel(c, cx, cy, color);
        return;
    }
    int half = r;
    for (int dy = 0; dy <= r; dy++) {
        while (half > 0 && half * half + dy * dy > r * r + r)
            half--;
        gfx_hline(c, cx - half, cy + dy, 2 * half + 1, color);
        if (dy)
            gfx_hline(c, cx - half, cy - dy, 2 * half + 1, color);
    }
}

void gfx_fill_circle_alpha(struct canvas *c, int cx, int cy, int r, uint32_t color,
                           unsigned alpha)
{
    int half = r;
    for (int dy = 0; dy <= r; dy++) {
        while (half > 0 && half * half + dy * dy > r * r + r)
            half--;
        gfx_fill_alpha(c, cx - half, cy + dy, 2 * half + 1, 1, color, alpha);
        if (dy)
            gfx_fill_alpha(c, cx - half, cy - dy, 2 * half + 1, 1, color, alpha);
    }
}

/* Width of a rounded rectangle's row: full, minus the corner's indent. */
static int corner_indent(int row, int h, int r)
{
    int d = row < r ? r - row : row >= h - r ? row - (h - r - 1) : 0;
    if (d == 0)
        return 0;
    int half = r;                            /* largest half with half^2+d^2 <= r^2 */
    while (half > 0 && half * half + d * d > r * r + r)
        half--;
    return r - half;
}

void gfx_round_rect(struct canvas *c, int x, int y, int w, int h, int r, uint32_t color)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int row = 0; row < h; row++) {
        int in = corner_indent(row, h, r);
        gfx_hline(c, x + in, y + row, w - 2 * in, color);
    }
}

void gfx_round_rect_outline(struct canvas *c, int x, int y, int w, int h, int r,
                            uint32_t color)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    gfx_hline(c, x + corner_indent(0, h, r), y, w - 2 * corner_indent(0, h, r), color);
    gfx_hline(c, x + corner_indent(h - 1, h, r), y + h - 1,
              w - 2 * corner_indent(h - 1, h, r), color);
    for (int row = 1; row < h - 1; row++) {
        /* each edge pixel reaches toward its neighbours' edges: no gaps */
        int in = corner_indent(row, h, r);
        int up = corner_indent(row - 1, h, r), down = corner_indent(row + 1, h, r);
        int reach = (up > down ? up : down) - 1;
        int len = reach > in ? reach - in + 1 : 1;
        gfx_hline(c, x + in, y + row, len, color);
        gfx_hline(c, x + w - in - len, y + row, len, color);
    }
}

void gfx_round_gradient(struct canvas *c, int x, int y, int w, int h, int r,
                        uint32_t top, uint32_t bottom)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int row = 0; row < h; row++) {
        int in = corner_indent(row, h, r);
        gfx_hline(c, x + in, y + row, w - 2 * in,
                  gfx_mix(top, bottom, (unsigned)row, (unsigned)(h > 1 ? h - 1 : 1)));
    }
}

void gfx_gradient(struct canvas *c, int x, int y, int w, int h, uint32_t top,
                  uint32_t bottom)
{
    for (int j = 0; j < h; j++)
        gfx_hline(c, x, y + j, w, gfx_mix(top, bottom, (unsigned)j,
                                          (unsigned)(h > 1 ? h - 1 : 1)));
}

/* A soft shadow: rings around the box, darkest next to it and fading
 * outwards, pushed a little down. Only the RING is blended, never the
 * inside: the window drawn on top covers that anyway, and a full-size
 * blend per ring would cost millions of pixels per window per frame. */
void gfx_shadow(struct canvas *c, int x, int y, int w, int h, int size)
{
    y += size / 3;
    for (int i = 1; i <= size; i++) {
        unsigned a = (unsigned)(70 * (size - i + 1) / size / 2 + 2);
        int rx = x - i, ry = y - i, rw = w + 2 * i, rh = h + 2 * i;
        gfx_fill_alpha(c, rx, ry, rw, 1, 0, a);              /* top    */
        gfx_fill_alpha(c, rx, ry + rh - 1, rw, 1, 0, a);     /* bottom */
        gfx_fill_alpha(c, rx, ry + 1, 1, rh - 2, 0, a);      /* left   */
        gfx_fill_alpha(c, rx + rw - 1, ry + 1, 1, rh - 2, 0, a);
    }
    gfx_fill_alpha(c, x, y + h - size / 3, w, size / 3, 0, 40); /* below the box */
}

/* ---- text ------------------------------------------------------------------------ */
static void glyph(struct canvas *c, int x, int y, unsigned char ch, uint32_t color, int scale)
{
    if (!font)
        return;
    const uint8_t *g = font + ch * GFX_FONT_H;
    for (int row = 0; row < GFX_FONT_H; row++) {
        uint8_t bits = g[row];
        if (!bits)
            continue;
        for (int col = 0; col < GFX_FONT_W; col++)
            if (bits & (0x80 >> col)) {
                if (scale == 1)
                    gfx_pixel(c, x + col, y + row, color);
                else
                    gfx_fill(c, x + col * scale, y + row * scale, scale, scale, color);
            }
    }
}

int gfx_text_scaled(struct canvas *c, int x, int y, const char *s, uint32_t color, int scale)
{
    int x0 = x;
    for (; *s; s++) {
        if (*s == '\n') {
            x = x0;
            y += GFX_FONT_H * scale;
            continue;
        }
        glyph(c, x, y, (unsigned char)*s, color, scale);
        x += GFX_FONT_W * scale;
    }
    return x - x0;
}

int gfx_text(struct canvas *c, int x, int y, const char *s, uint32_t color)
{
    return gfx_text_scaled(c, x, y, s, color, 1);
}

/* "Bold" the cheap way: draw it twice, one pixel apart. */
int gfx_text_bold(struct canvas *c, int x, int y, const char *s, uint32_t color)
{
    gfx_text(c, x + 1, y, s, color);
    return gfx_text(c, x, y, s, color) + 1;
}

void gfx_char(struct canvas *c, int x, int y, unsigned char ch, uint32_t color)
{
    glyph(c, x, y, ch, color, 1);
}

int gfx_text_width(const char *s)
{
    int n = 0;
    while (*s && *s != '\n')
        n++, s++;
    return n * GFX_FONT_W;
}

/* ---- copying ----------------------------------------------------------------------- */
static void copy32(uint32_t *dst, const uint32_t *src, int n)
{
#ifdef PAULOS_HOST_TEST
    memcpy(dst, src, (size_t)n * 4);
#else
    /* REP MOVSL: one instruction copies ECX doublewords from [ESI] to
     * [EDI]. CPUs (and QEMU) turn it into a fast block move. */
    __asm__ volatile ("rep movsl" : "+D"(dst), "+S"(src), "+c"(n) : : "memory");
#endif
}

void gfx_copy_rect(struct canvas *dst, const struct canvas *src, int x, int y, int w, int h)
{
    if (!clip(dst, &x, &y, &w, &h))
        return;
    if (x + w > src->w) w = src->w - x;
    if (y + h > src->h) h = src->h - y;
    if (w <= 0 || h <= 0)
        return;
    for (int j = 0; j < h; j++)
        copy32(dst->px + (y + j) * dst->pitch + x, src->px + (y + j) * src->pitch + x, w);
}

void gfx_blit(struct canvas *dst, int x, int y, const struct canvas *src)
{
    int sx = 0, sy = 0, w = src->w, h = src->h;
    int dx = x, dy = y;
    if (!clip(dst, &dx, &dy, &w, &h))
        return;
    sx = dx - x;
    sy = dy - y;
    for (int j = 0; j < h; j++)
        copy32(dst->px + (dy + j) * dst->pitch + dx, src->px + (sy + j) * src->pitch + sx, w);
}
