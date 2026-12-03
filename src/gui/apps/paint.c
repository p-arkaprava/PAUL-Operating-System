/* src/gui/apps/paint.c - a paint program (Day 39).
 *
 * The picture is its own canvas in the heap (640 x 440 pixels); the
 * window shows it. Tools:
 *   brush / eraser   a thick line from the last mouse position to this one
 *                    (mouse packets arrive ~100 times a second; joining
 *                    them with lines makes a fast stroke continuous)
 *   line, box, oval  a PREVIEW is drawn over the picture while you drag;
 *                    only on release is it drawn INTO the picture
 *   fill             flood fill, with a SCANLINE algorithm: fill a whole
 *                    horizontal run at once, push the runs above and
 *                    below - far fewer steps than pixel-by-pixel recursion
 *                    (which would also overflow our 16 KiB kernel stack)
 * Save writes the picture as a PPM, the simplest real image format:
 * a text header "P6 width height 255" and then raw R, G, B bytes. */
#include "apps.h"
#include "format.h"
#include "heap.h"
#include "mouse.h"
#include "ramfs.h"
#include "string.h"
#include "ui.h"
#include "wm.h"

#define IMG_W 640
#define IMG_H 440
#define LEFT  60
#define TOP   46
#define W     (LEFT + IMG_W + 8)
#define H     (TOP + IMG_H + 8)

enum tool { T_BRUSH, T_LINE, T_BOX, T_OVAL, T_FILL, T_ERASER, T_COUNT };
static const char *const tool_names[T_COUNT] = { "Brush", "Line", "Box", "Oval", "Fill", "Eraser" };

static const uint32_t palette[] = {
    0x1E2230, 0xFFFFFF, 0x9AA3B5, 0xFF6B6B, 0xFF9F43, 0xFFD866, 0x7EE08A,
    0x2EB872, 0x5FD7E8, 0x3D6FE0, 0xB06CFF, 0xFF79C6, 0x8B5A2B, 0x0E5E6F,
};
#define NPAL ((int)(sizeof palette / sizeof palette[0]))

struct paint {
    struct canvas img;
    enum tool tool;
    int       color, size;
    int       drawing, x0, y0, x1, y1, last_x, last_y;
};

/* ---- flood fill ------------------------------------------------------------------- */
static void flood_fill(struct canvas *c, int x, int y, uint32_t col)
{
    uint32_t target = gfx_get(c, x, y);
    if (target == col)
        return;
    int cap = 8192, top = 0;
    int *stack = kmalloc((size_t)cap * 2 * sizeof(int));
    if (!stack)
        return;
    stack[top++] = x;
    stack[top++] = y;
    while (top) {
        int sy = stack[--top], sx = stack[--top];
        if (gfx_get(c, sx, sy) != target)
            continue;
        int l = sx, r = sx;
        while (l > 0 && gfx_get(c, l - 1, sy) == target) l--;
        while (r < c->w - 1 && gfx_get(c, r + 1, sy) == target) r++;
        gfx_hline(c, l, sy, r - l + 1, col);
        for (int dy = -1; dy <= 1; dy += 2) {           /* runs above and below */
            int ny = sy + dy;
            if (ny < 0 || ny >= c->h)
                continue;
            for (int i = l; i <= r; i++) {
                if (gfx_get(c, i, ny) == target && (i == l || gfx_get(c, i - 1, ny) != target)) {
                    if (top + 2 > cap * 2)
                        break;                         /* give up rather than overflow */
                    stack[top++] = i;
                    stack[top++] = ny;
                }
            }
        }
    }
    kfree(stack);
}

static void shape(struct canvas *c, struct paint *p, uint32_t col)
{
    int x0 = p->x0 < p->x1 ? p->x0 : p->x1, x1 = p->x0 < p->x1 ? p->x1 : p->x0;
    int y0 = p->y0 < p->y1 ? p->y0 : p->y1, y1 = p->y0 < p->y1 ? p->y1 : p->y0;
    switch (p->tool) {
    case T_LINE:
        gfx_thick_line(c, p->x0, p->y0, p->x1, p->y1, p->size, col);
        break;
    case T_BOX:
        for (int i = 0; i < p->size / 2 + 1; i++)
            gfx_rect(c, x0 + i, y0 + i, x1 - x0 + 1 - 2 * i, y1 - y0 + 1 - 2 * i, col);
        break;
    case T_OVAL: {                       /* an ellipse, from its parametric form */
        int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, rx = (x1 - x0) / 2, ry = (y1 - y0) / 2;
        int px = cx + rx, py = cy;
        for (int a = 3; a <= 360; a += 3) {
            int nx = cx + gfx_cos(a) * rx / 1024, ny = cy + gfx_sin(a) * ry / 1024;
            gfx_thick_line(c, px, py, nx, ny, p->size, col);
            px = nx;
            py = ny;
        }
        break;
    }
    default:
        break;
    }
}

/* ---- drawing the window ----------------------------------------------------------------- */
static void tool_glyph(struct canvas *c, enum tool t, int x, int y, uint32_t col)
{
    switch (t) {
    case T_BRUSH:
        gfx_thick_line(c, x + 8, y + 22, x + 22, y + 8, 4, col);
        gfx_fill_circle(c, x + 8, y + 22, 4, col);
        break;
    case T_LINE:   gfx_thick_line(c, x + 6, y + 24, x + 24, y + 6, 2, col); break;
    case T_BOX:    gfx_rect(c, x + 6, y + 8, 19, 15, col); gfx_rect(c, x + 7, y + 9, 17, 13, col); break;
    case T_OVAL:   gfx_circle(c, x + 15, y + 15, 9, col); gfx_circle(c, x + 15, y + 15, 10, col); break;
    case T_FILL:
        gfx_round_rect(c, x + 7, y + 10, 14, 14, 3, col);
        gfx_fill_circle(c, x + 23, y + 20, 3, col);
        gfx_line(c, x + 14, y + 4, x + 14, y + 10, col);
        break;
    case T_ERASER:
        gfx_round_rect(c, x + 6, y + 12, 20, 10, 3, col);
        gfx_fill(c, x + 6, y + 12, 8, 10, RGB(255, 120, 140));
        break;
    default: break;
    }
}

static void paint_window(struct window *w, struct canvas *c)
{
    struct paint *p = w->data;
    /* top bar: colours, sizes, Clear, Save */
    gfx_fill(c, 0, 0, c->w, TOP - 6, ui.panel);
    for (int i = 0; i < NPAL; i++) {
        int x = LEFT + i * 28;
        if (i == p->color)
            gfx_round_rect(c, x - 3, 5, 28, 28, 6, ui.accent);
        gfx_round_rect(c, x, 8, 22, 22, 5, ui.dark ? RGB(10, 12, 18) : RGB(190, 196, 208));
        gfx_round_rect(c, x + 1, 9, 20, 20, 4, palette[i]);
    }
    static const int sizes[] = { 2, 6, 14 };
    for (int i = 0; i < 3; i++) {
        int x = LEFT + NPAL * 28 + 12 + i * 30;
        if (p->size == sizes[i])
            gfx_round_rect(c, x, 5, 28, 28, 6, ui.selection);
        gfx_fill_circle(c, x + 14, 19, sizes[i] / 2 + 1, ui.text);
    }
    ui_button(c, c->w - 148, 6, 66, 28, "Clear", ui_hover(w, c->w - 148, 6, 66, 28), 0);
    ui_button(c, c->w - 76, 6, 66, 28, "Save", ui_hover(w, c->w - 76, 6, 66, 28), 1);

    /* tools on the left */
    for (int t = 0; t < T_COUNT; t++) {
        int y = TOP + t * 48;
        int hover = ui_hover(w, 8, y, 44, 44);
        if (t == (int)p->tool)
            gfx_round_rect(c, 8, y, 44, 44, 8, ui.accent);
        else if (hover)
            gfx_round_rect(c, 8, y, 44, 44, 8, ui.selection);
        tool_glyph(c, (enum tool)t, 15, y + 7, t == (int)p->tool ? 0xFFFFFF : ui.text);
    }
    gfx_text(c, 6, TOP + T_COUNT * 48 + 8, tool_names[p->tool], ui.text_dim);

    /* the picture, with a frame and the shape preview */
    gfx_rect(c, LEFT - 1, TOP - 1, IMG_W + 2, IMG_H + 2, ui.dark ? RGB(10, 12, 18) : RGB(190, 196, 208));
    gfx_blit(c, LEFT, TOP, &p->img);
    if (p->drawing && p->tool >= T_LINE && p->tool <= T_OVAL) {
        struct canvas view;
        canvas_sub(&view, c, LEFT, TOP, IMG_W, IMG_H);
        shape(&view, p, palette[p->color]);
    }
}

static void mouse(struct window *w, const struct wm_mouse *m)
{
    struct paint *p = w->data;
    int ix = m->x - LEFT, iy = m->y - TOP;
    uint32_t col = palette[p->color];

    if (m->pressed & MOUSE_LEFT) {
        if (m->y < TOP - 6) {                         /* the top bar */
            for (int i = 0; i < NPAL; i++)
                if (ui_hit(m, LEFT + i * 28, 8, 22, 22))
                    p->color = i;
            static const int sizes[] = { 2, 6, 14 };
            for (int i = 0; i < 3; i++)
                if (ui_hit(m, LEFT + NPAL * 28 + 12 + i * 30, 5, 28, 28))
                    p->size = sizes[i];
            return;
        }
        if (m->x < LEFT - 4) {                         /* the tools */
            for (int t = 0; t < T_COUNT; t++)
                if (ui_hit(m, 8, TOP + t * 48, 44, 44))
                    p->tool = (enum tool)t;
            return;
        }
        if (p->tool == T_FILL) {
            flood_fill(&p->img, ix, iy, col);
            return;
        }
        p->drawing = 1;
        p->x0 = p->x1 = p->last_x = ix;
        p->y0 = p->y1 = p->last_y = iy;
        if (p->tool == T_BRUSH || p->tool == T_ERASER)
            gfx_fill_circle(&p->img, ix, iy, p->size / 2, p->tool == T_ERASER ? 0xFFFFFF : col);
    }
    if (m->pressed & MOUSE_RIGHT)                     /* right click: pick a colour */
        for (int i = 0; i < NPAL; i++)
            if (palette[i] == gfx_get(&p->img, ix, iy))
                p->color = i;
    if (p->drawing && (m->buttons & MOUSE_LEFT)) {
        p->x1 = ix;
        p->y1 = iy;
        if (p->tool == T_BRUSH || p->tool == T_ERASER) {
            int size = p->tool == T_ERASER ? p->size * 2 + 6 : p->size;
            gfx_thick_line(&p->img, p->last_x, p->last_y, ix, iy, size,
                           p->tool == T_ERASER ? 0xFFFFFF : col);
            p->last_x = ix;
            p->last_y = iy;
        }
    }
    if ((m->released & MOUSE_LEFT) && p->drawing) {
        p->drawing = 0;
        shape(&p->img, p, col);                        /* commit line / box / oval */
    }
    if (m->released & MOUSE_LEFT) {
        struct rect r;
        wm_content(w, &r);
        if (ui_hit(m, r.w - 148, 6, 66, 28)) {
            gfx_fill(&p->img, 0, 0, IMG_W, IMG_H, 0xFFFFFF);
        } else if (ui_hit(m, r.w - 76, 6, 66, 28)) {
            /* PPM: header, then 3 bytes per pixel */
            size_t head_len, size = (size_t)IMG_W * IMG_H * 3 + 32;
            char *buf = kmalloc(size);
            if (!buf)
                return;
            ksnprintf(buf, 32, "P6\n%d %d\n255\n", IMG_W, IMG_H);
            head_len = strlen(buf);
            uint8_t *o = (uint8_t *)buf + head_len;
            for (int y = 0; y < IMG_H; y++)
                for (int x = 0; x < IMG_W; x++) {
                    uint32_t px = p->img.px[y * IMG_W + x];
                    *o++ = (uint8_t)(px >> 16);
                    *o++ = (uint8_t)(px >> 8);
                    *o++ = (uint8_t)px;
                }
            struct fs_node *f = fs_lookup(fs_root(), "/home/paul/drawing.ppm");
            int err = f ? FS_OK : fs_create(fs_root(), "/home/paul/drawing.ppm", FS_FILE, &f);
            if (!err)
                err = fs_write(f, buf, (size_t)(o - (uint8_t *)buf));
            kfree(buf);
            wm_toast(err ? "Save failed" : "Saved /home/paul/drawing.ppm");
        }
    }
}

static void on_close(struct window *w)
{
    struct paint *p = w->data;
    kfree(p->img.px);
    kfree(p);
}

void paint_open(void)
{
    struct paint *p = kcalloc(1, sizeof *p);
    uint32_t *px = kmalloc(IMG_W * IMG_H * 4);
    if (!p || !px) {
        kfree(p);
        kfree(px);
        return;
    }
    canvas_init(&p->img, px, IMG_W, IMG_H, IMG_W);
    gfx_fill(&p->img, 0, 0, IMG_W, IMG_H, 0xFFFFFF);
    p->size = 6;
    p->color = 9;
    struct window *w = wm_open("paint", "Paint", ICON_PAINT, W, H);
    if (!w) {
        on_close(&(struct window){ .data = p });
        return;
    }
    w->data = p;
    w->paint = paint_window;
    w->mouse = mouse;
    w->close = on_close;
}
