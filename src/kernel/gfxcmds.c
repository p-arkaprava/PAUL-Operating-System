/* src/kernel/gfxcmds.c - the "graphics" command group (Week 6). */
#include <stdint.h>
#include "console.h"
#include "display.h"
#include "format.h"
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

static const struct command cmds[] = {
    { "gfxtest", "switch to 1024x768 graphics and back",  cmd_gfxtest },
};

const struct command_group gfx_commands = {
    "graphics", cmds, sizeof cmds / sizeof cmds[0]
};
