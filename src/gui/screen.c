/* src/gui/screen.c - a double-buffered graphics screen (Day 35). */
#include "cursor.h"
#include "display.h"
#include "heap.h"
#include "screen.h"

static struct canvas front, back;
static uint32_t     *back_pixels;
static int           cur_on;

int screen_open(int w, int h)
{
    struct framebuffer fb;
    back_pixels = kmalloc((size_t)w * (size_t)h * 4);
    if (!back_pixels)
        return -1;
    if (display_graphics((uint32_t)w, (uint32_t)h, &fb) != 0) {
        kfree(back_pixels);
        back_pixels = 0;
        return -1;
    }
    canvas_init(&front, fb.pixels, (int)fb.width, (int)fb.height, (int)fb.pitch);
    canvas_init(&back, back_pixels, (int)fb.width, (int)fb.height, (int)fb.width);
    gfx_set_font(display_font());
    return 0;
}

void screen_close(void)
{
    cur_on = 0;
    display_text();
    kfree(back_pixels);
    back_pixels = 0;
}

struct canvas *screen_back(void)  { return &back; }
struct canvas *screen_front(void) { return &front; }

/* ---- the mouse pointer (Day 36) ------------------------------------------
 * The pointer is drawn ONLY on the front buffer, never into the back
 * buffer. To move it: copy the old spot back from the back buffer (that
 * erases it), then draw it at the new spot. Two 16x20 copies instead of a
 * whole 1024x768 frame: the pointer stays smooth however busy the scene. */
static int cur_x, cur_y;
static enum cursor_shape cur_shape;

static void draw_pointer(void)
{
    if (cur_on)
        cursor_draw(&front, cur_x, cur_y, cur_shape);
}

static void erase_pointer(void)
{
    if (cur_on) {
        struct rect r = cursor_bounds(cur_x, cur_y, cur_shape);
        gfx_copy_rect(&front, &back, r.x, r.y, r.w, r.h);
    }
}

void screen_pointer(int x, int y, enum cursor_shape shape, int visible)
{
    if (x == cur_x && y == cur_y && shape == cur_shape && visible == cur_on)
        return;
    erase_pointer();
    cur_x = x;
    cur_y = y;
    cur_shape = shape;
    cur_on = visible;
    draw_pointer();
}

void screen_present(void)
{
    gfx_blit(&front, 0, 0, &back);
    draw_pointer();
}

void screen_present_rect(int x, int y, int w, int h)
{
    gfx_copy_rect(&front, &back, x, y, w, h);
    struct rect r = cursor_bounds(cur_x, cur_y, cur_shape);
    if (r.x < x + w && x < r.x + r.w && r.y < y + h && y < r.y + r.h)
        draw_pointer();                  /* the copy covered part of it */
}
