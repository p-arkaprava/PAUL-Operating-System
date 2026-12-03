/* src/kernel/gfxcmds.c - the "graphics" command group (Week 6). */
#include <stdint.h>
#include "console.h"
#include "display.h"
#include "desktop.h"
#include "format.h"
#include "io.h"
#include "keyboard.h"
#include "wm.h"
#include "gfx.h"
#include "irqflags.h"
#include "mouse.h"
#include "random.h"
#include "screen.h"
#include "timer.h"
#include "input.h"
#include "readline.h"
#include "shell.h"
#include "string.h"
#include "theme.h"
#include "vga.h"

/* Day 34: raw pixels, before there is any drawing library. */
static void put_char(struct framebuffer *fb, uint32_t x, uint32_t y,
                     unsigned char c, uint32_t color, uint32_t scale)
{
    const uint8_t *glyph = display_font() + c * FONT_H;
    for (uint32_t row = 0; row < FONT_H * scale; row++)
        for (uint32_t col = 0; col < FONT_W * scale; col++)
            if (glyph[row / scale] & (0x80 >> (col / scale)))
                fb->pixels[(y + row) * fb->pitch + x + col] = color;
}

static void put_text(struct framebuffer *fb, uint32_t x, uint32_t y,
                     const char *s, uint32_t color, uint32_t scale)
{
    for (; *s; s++, x += FONT_W * scale)
        put_char(fb, x, y, (unsigned char)*s, color, scale);
}

static void cmd_gfxtest(const char *args)
{
    (void)args;
    struct framebuffer fb;
    if (!display_available()) {
        kprintf("gfxtest: no BGA graphics card (run Paul OS in QEMU or Bochs)\n");
        return;
    }
    if (display_graphics(1024, 768, &fb) != 0) {
        kprintf("gfxtest: could not set 1024x768x32\n");
        return;
    }

    /* 1. a vertical gradient: every row its own colour (0x00RRGGBB) */
    for (uint32_t y = 0; y < fb.height; y++) {
        uint32_t r = 10 + y * 60 / fb.height, g = 14 + y * 20 / fb.height,
                 b = 40 + y * 120 / fb.height;
        uint32_t color = r << 16 | g << 8 | b;
        for (uint32_t x = 0; x < fb.width; x++)
            fb.pixels[y * fb.pitch + x] = color;
    }
    /* 2. the 16 text colours of the current theme, now as true RGB */
    for (uint8_t i = 0; i < 16; i++) {
        uint8_t r, g, b;
        vga_get_rgb(i, &r, &g, &b);
        for (uint32_t y = 300; y < 420; y++)
            for (uint32_t x = 32 + i * 60u; x < 32 + i * 60u + 56; x++)
                fb.pixels[y * fb.pitch + x] = (uint32_t)r << 16 | (uint32_t)g << 8 | b;
    }
    /* 3. text, drawn from the VGA font we rescued from plane 2 */
    char line[96];
    put_text(&fb, 32, 60, "Paul OS in graphics mode", 0xFFFFFF, 4);
    ksnprintf(line, sizeof line, "%ux%u, 32 bits per pixel, framebuffer at %#x",
              (unsigned)fb.width, (unsigned)fb.height, (unsigned)fb.phys);
    put_text(&fb, 32, 150, line, 0x9FD7FF, 2);
    put_text(&fb, 32, 200, "786,432 pixels, each one a 32-bit number: 0x00RRGGBB",
             0xC8CED8, 1);
    ksnprintf(line, sizeof line, "theme '%s' as true colour:", theme_current()->name);
    put_text(&fb, 32, 270, line, 0xFFD866, 1);
    put_text(&fb, 32, 700, "Press any key to go back to text mode.", 0xFFFFFF, 2);

    read_key();
    display_text();
    kprintf("back in text mode; the screen was kept in a shadow buffer.\n");
}

/* Day 35: the drawing library, double buffered, animated. */
struct ball { int x, y, dx, dy, r; uint32_t color; };

static void cmd_gfxdemo(const char *args)
{
    (void)args;
    if (!display_available() || screen_open(1024, 768) != 0) {
        kprintf("gfxdemo: graphics not available\n");
        return;
    }
    struct canvas *c = screen_back();
    static const uint32_t palette[] = { 0xFF6B6B, 0xFFD866, 0x7EE08A, 0x5FD7E8,
                                        0x6C9EF8, 0xD58CFF, 0xFF9F43, 0xFFFFFF };
    struct ball balls[14];
    for (int i = 0; i < 14; i++) {
        balls[i].r = 18 + (int)(krandom() % 40);
        balls[i].x = 100 + (int)(krandom() % 800);
        balls[i].y = 100 + (int)(krandom() % 500);
        balls[i].dx = (int)(krandom() % 9) - 4;
        balls[i].dy = (int)(krandom() % 9) - 4;
        if (!balls[i].dx) balls[i].dx = 3;
        if (!balls[i].dy) balls[i].dy = -2;
        balls[i].color = palette[i % 8];
    }
    uint64_t t0 = timer_uptime_ms();
    unsigned frames = 0, fps = 0;
    char line[64];

    while (input_trygetc() < 0) {
        /* 1. background: a gradient, and a grid */
        gfx_gradient(c, 0, 0, c->w, c->h, RGB(12, 16, 40), RGB(60, 24, 90));
        for (int x = 0; x < c->w; x += 64)
            gfx_fill_alpha(c, x, 0, 1, c->h, 0xFFFFFF, 18);
        for (int y = 0; y < c->h; y += 64)
            gfx_fill_alpha(c, 0, y, c->w, 1, 0xFFFFFF, 18);

        /* 2. balls: move, bounce, draw translucent with a highlight */
        for (int i = 0; i < 14; i++) {
            struct ball *b = &balls[i];
            b->x += b->dx;
            b->y += b->dy;
            if (b->x - b->r < 0 || b->x + b->r >= c->w) b->dx = -b->dx;
            if (b->y - b->r < 0 || b->y + b->r >= c->h) b->dy = -b->dy;
            gfx_fill_circle(c, b->x + 6, b->y + 8, b->r, gfx_blend(gfx_get(c, b->x, b->y), 0, 90));
            gfx_fill_circle(c, b->x, b->y, b->r, b->color);
            gfx_fill_circle(c, b->x - b->r / 3, b->y - b->r / 3, b->r / 3,
                            gfx_blend(b->color, 0xFFFFFF, 140));
        }

        /* 3. a "window": shadow, rounded body, title bar, text */
        gfx_shadow(c, 312, 230, 400, 220, 12);
        gfx_round_rect(c, 312, 230, 400, 220, 10, RGB(245, 246, 250));
        gfx_set_clip(c, 312, 230, 400, 36);
        gfx_round_rect(c, 312, 230, 400, 60, 10, RGB(43, 76, 158));
        gfx_reset_clip(c);
        gfx_fill_circle(c, 690, 248, 7, 0xFF5F57);
        gfx_fill_circle(c, 668, 248, 7, 0xFEBC2E);
        gfx_fill_circle(c, 646, 248, 7, 0x28C840);
        gfx_text_bold(c, 330, 240, "Double buffering", 0xFFFFFF);
        gfx_text(c, 332, 284, "Everything is drawn into a back buffer", RGB(40, 44, 60));
        gfx_text(c, 332, 304, "in RAM, then copied to the screen in", RGB(40, 44, 60));
        gfx_text(c, 332, 324, "one go: no flicker.", RGB(40, 44, 60));
        ksnprintf(line, sizeof line, "%u frames per second", fps);
        gfx_round_rect(c, 332, 360, 220, 30, 15, RGB(126, 224, 138));
        gfx_text_bold(c, 350, 367, line, RGB(20, 60, 30));
        gfx_text(c, 332, 408, "Press any key to return.", RGB(110, 116, 140));
        gfx_line(c, 560, 375, 690, 375, RGB(200, 204, 214));
        gfx_circle(c, 690, 375, 12, RGB(43, 76, 158));

        /* 4. show it */
        screen_present();
        frames++;
        uint64_t now = timer_uptime_ms();
        if (now - t0 >= 1000) {
            fps = (unsigned)(frames * 1000 / (now - t0));
            frames = 0;
            t0 = now;
        }
        sti_hlt();                       /* at most one frame per timer tick */
    }
    screen_close();
    kprintf("gfxdemo: last measured %u frames per second\n", fps);
}

/* Day 36: the mouse. Drag to draw, right button picks a new colour,
 * wheel changes the brush, any key leaves. */
static void cmd_mousetest(const char *args)
{
    (void)args;
    if (!mouse_present()) {
        kprintf("mousetest: no PS/2 mouse\n");
        return;
    }
    if (!display_available() || screen_open(1024, 768) != 0) {
        kprintf("mousetest: graphics not available\n");
        return;
    }
    static const uint32_t colors[] = { 0xFF6B6B, 0xFFD866, 0x7EE08A, 0x5FD7E8,
                                       0x6C9EF8, 0xD58CFF, 0x202020 };
    struct canvas *c = screen_back();
    int color = 0, brush = 4, last_x = -1, last_y = -1;
    mouse_set_bounds(c->w, c->h);
    mouse_flush();

    gfx_fill(c, 0, 0, c->w, c->h, RGB(250, 248, 240));
    for (int dirty = 1; input_trygetc() < 0; sti_hlt()) {
        struct mouse_event ev;
        int moved = 0;
        while (mouse_poll(&ev)) {
            moved = 1;
            if (ev.pressed & MOUSE_RIGHT)
                color = (color + 1) % 7, dirty = 1;
            if (ev.wheel)
                brush = brush - ev.wheel < 1 ? 1 : brush - ev.wheel > 30 ? 30 : brush - ev.wheel,
                dirty = 1;
            if (ev.buttons & MOUSE_LEFT) {
                if (last_x < 0)
                    gfx_fill_circle(c, ev.x, ev.y, brush, colors[color]);
                else
                    gfx_thick_line(c, last_x, last_y, ev.x, ev.y, brush * 2, colors[color]);
                last_x = ev.x;
                last_y = ev.y;
                dirty = 1;
            } else {
                last_x = -1;
            }
        }
        if (dirty) {
            char line[128];
            gfx_fill(c, 0, 0, c->w, 28, RGB(43, 76, 158));
            ksnprintf(line, sizeof line, "Mouse test  |  left: draw   right: colour   "
                      "wheel: brush (%d)   any key: quit  |  %u packets%s", brush,
                      (unsigned)mouse_packet_count(), mouse_has_wheel() ? "" : "  (no wheel)");
            gfx_text(c, 10, 6, line, 0xFFFFFF);
            gfx_fill_circle(c, c->w - 20, 14, 8, colors[color]);
            screen_present();
            dirty = 0;
        }
        if (moved) {
            int x, y;
            uint8_t b;
            mouse_position(&x, &y, &b);
            screen_pointer(x, y, b & MOUSE_LEFT ? CURSOR_MOVE : CURSOR_ARROW, 1);
        }
    }
    screen_close();
    kprintf("mousetest: %u packets received\n", (unsigned)mouse_packet_count());
}

/* Turn the (virtual) machine off. ACPI does it properly; these are the
 * shortcuts emulators offer: QEMU, Bochs/older QEMU, VirtualBox. */
static void __attribute__((noreturn)) power_off(void)
{
    kprintf("shutting down...\n");
    outw(0x604, 0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);
    vga_set_color(VGA_COLOR_YELLOW, VGA_COLOR_BLACK);
    kprintf("\n  It is now safe to turn off your computer.\n");
    for (;;)
        __asm__ volatile ("cli; hlt");
}

/* Week 6: the desktop. */
static void cmd_gui(const char *args)
{
    (void)args;
    if (!display_available()) {
        kprintf("gui: no BGA graphics card (run Paul OS in QEMU or Bochs)\n");
        return;
    }
    if (!mouse_present())
        kprintf("gui: no mouse found - the desktop needs one\n");
    if (wm_run(NULL) != 0) {
        kprintf("gui: not enough memory for the desktop\n");
        return;
    }
    switch (desktop_exit_action()) {
    case EXIT_REBOOT:   kbd_reboot();       /* neither returns */
    case EXIT_SHUTDOWN: power_off();        /* fall through */
    default:            kprintf("back in the terminal. 'gui' returns to the desktop.\n");
    }
}

/* Day 40: boot straight into the desktop ("gui" on the kernel command
 * line - a GRUB menu entry, or make run-gui). */
void gfx_boot_desktop(void)
{
    kprintf("starting the desktop (kernel command line: gui)...\n");
    cmd_gui("");
}

static const struct command cmds[] = {
    { "gui",     "the graphical desktop (mouse, windows)", cmd_gui },
    { "mousetest", "draw with the mouse (graphics mode)", cmd_mousetest },
    { "gfxtest", "switch to 1024x768 graphics and back",  cmd_gfxtest },
    { "gfxdemo", "animated double-buffered drawing demo", cmd_gfxdemo },
};

const struct command_group gfx_commands = {
    "graphics", cmds, sizeof cmds / sizeof cmds[0]
};
