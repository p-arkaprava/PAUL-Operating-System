/* src/gui/screen.c - a double-buffered graphics screen (Day 35). */
#include "display.h"
#include "heap.h"
#include "screen.h"

static struct canvas front, back;
static uint32_t     *back_pixels;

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
    display_text();
    kfree(back_pixels);
    back_pixels = 0;
}

struct canvas *screen_back(void)  { return &back; }
struct canvas *screen_front(void) { return &front; }

void screen_present(void)
{
    gfx_blit(&front, 0, 0, &back);
}

void screen_present_rect(int x, int y, int w, int h)
{
    gfx_copy_rect(&front, &back, x, y, w, h);
}
