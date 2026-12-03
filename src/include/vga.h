/* src/include/vga.h - VGA text-mode console (80x25, memory at 0xB8000). */
#ifndef PAULOS_VGA_H
#define PAULOS_VGA_H

#include <stddef.h>
#include <stdint.h>

#define VGA_WIDTH  80
#define VGA_HEIGHT 25

enum vga_color {
    VGA_COLOR_BLACK = 0,
    VGA_COLOR_BLUE = 1,
    VGA_COLOR_GREEN = 2,
    VGA_COLOR_CYAN = 3,
    VGA_COLOR_RED = 4,
    VGA_COLOR_MAGENTA = 5,
    VGA_COLOR_BROWN = 6,
    VGA_COLOR_LIGHT_GREY = 7,
    VGA_COLOR_DARK_GREY = 8,
    VGA_COLOR_LIGHT_BLUE = 9,
    VGA_COLOR_LIGHT_GREEN = 10,
    VGA_COLOR_LIGHT_CYAN = 11,
    VGA_COLOR_LIGHT_RED = 12,
    VGA_COLOR_LIGHT_MAGENTA = 13,
    VGA_COLOR_YELLOW = 14,          /* "light brown" on real VGA */
    VGA_COLOR_WHITE = 15,
};

/* Code page 437 characters used for boxes and shading (Week 5). */
#define CP437_LIGHT   '\xB0'        /* light shade  */
#define CP437_MEDIUM  '\xB1'        /* medium shade */
#define CP437_DARK    '\xB2'        /* dark shade   */
#define CP437_BLOCK   '\xDB'        /* full block   */
#define CP437_LOWER   '\xDC'        /* lower half block */
#define CP437_UPPER   '\xDF'        /* upper half block */
#define CP437_BULLET  '\xFE'        /* small square */
#define CP437_DIAMOND '\x04'

void     vga_init(void);                       /* clear screen, show cursor   */
void     vga_clear(void);
void     vga_set_color(uint8_t fg, uint8_t bg);
uint8_t  vga_get_color(void);                  /* packed attribute byte       */
void     vga_set_attr(uint8_t attr);           /* restore a packed attribute  */
void     vga_putc(char c);                     /* \n \r \t \b + ANSI escapes  */
void     vga_write(const char *s);
void     vga_set_cursor(size_t col, size_t row);
void     vga_get_cursor(size_t *col, size_t *row);
uint16_t vga_read_cell(size_t col, size_t row);/* char | attr<<8 (for tests)  */

/* Status line (Day 18): row 0 stops scrolling; write it with vga_*_at. */
void     vga_reserve_status_line(void);
void     vga_put_at(size_t col, size_t row, char c, uint8_t attr);
void     vga_write_at(size_t col, size_t row, const char *s, uint8_t attr);

/* Week 5 (Day 29): drawing with characters. */
void     vga_fill(size_t col, size_t row, size_t w, size_t h, char c, uint8_t attr);
void     vga_box(size_t col, size_t row, size_t w, size_t h, uint8_t attr, int dbl);
size_t   vga_top_row(void);                    /* 0, or 1 with a status line  */

/* Week 5 (Day 30): scrollback. +n looks n lines further back, -n forward;
 * any new output returns to the live screen. */
void     vga_scrollback(int lines);
unsigned vga_scrollback_lines(void);           /* lines saved so far          */

/* Day 33: full-screen programs (the editor) save the screen and give it
 * back exactly as it was. buf holds VGA_WIDTH * VGA_HEIGHT cells. */
void     vga_save_screen(uint16_t *buf);
void     vga_restore_screen(const uint16_t *buf);
void     vga_cursor_visible(int on);

/* Day 34: send all text output to `shadow` (80x25 cells) instead of the
 * screen, e.g. while the display is in graphics mode. NULL = back to the
 * real screen (the shadow's contents are copied onto it). */
void     vga_redirect(uint16_t *shadow);
const volatile uint16_t *vga_cells(void);      /* where text goes right now */

/* Week 5 (Day 29): the colour palette. Each of the 16 text colours is an
 * index into the VGA DAC, which holds the real RGB value (6 bits each).
 * r, g, b are 0-255 here and get scaled down to 0-63. */
void     vga_palette_init(void);               /* colour i -> DAC entry i, no blink */
void     vga_set_rgb(uint8_t color, uint8_t r, uint8_t g, uint8_t b);
void     vga_get_rgb(uint8_t color, uint8_t *r, uint8_t *g, uint8_t *b);

static inline uint8_t vga_attr(uint8_t fg, uint8_t bg)
{
    return (uint8_t)(fg | bg << 4);
}

#endif
