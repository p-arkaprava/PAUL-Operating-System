/* tests/host/test_vga.c - run the VGA driver against a fake screen.
 *
 * Compiled with -DPAULOS_HOST_TEST, src/drivers/vga.c writes into
 * host_vga_buffer instead of 0xB8000, and calls our fake outb/inb below
 * instead of real port I/O. We play the role of the CRT controller. */
#include <stdio.h>
#include <stdint.h>
#include "vga.h"

uint16_t host_vga_buffer[VGA_WIDTH * VGA_HEIGHT];

/* ---- a tiny fake CRT controller ---------------------------------- */
static uint8_t crtc_index;
static uint8_t crtc_regs[256];

void outb(uint16_t port, uint8_t val)
{
    if (port == 0x3D4) crtc_index = val;
    else if (port == 0x3D5) crtc_regs[crtc_index] = val;
}

uint8_t inb(uint16_t port)
{
    return port == 0x3D5 ? crtc_regs[crtc_index] : 0;
}

static unsigned hw_cursor(void)
{
    return (unsigned)crtc_regs[0x0E] << 8 | crtc_regs[0x0F];
}

static char ch(int col, int row)
{
    return (char)(vga_read_cell(col, row) & 0xFF);
}

/* ---- tests ---------------------------------------------------------- */
static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

int main(void)
{
    size_t col, row;

    vga_init();
    CHECK(ch(0, 0) == ' ' && hw_cursor() == 0);
    CHECK((crtc_regs[0x0A] & 0x1F) == 14 && (crtc_regs[0x0B] & 0x1F) == 15);

    /* plain text + attribute byte */
    vga_set_color(VGA_COLOR_YELLOW, VGA_COLOR_BLUE);
    vga_write("Hi");
    CHECK(vga_read_cell(0, 0) == (uint16_t)('H' | (0x1E << 8)));
    CHECK(hw_cursor() == 2);

    /* \n and \r */
    vga_write("\nab\rX");
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 1 && ch(0, 1) == 'X' && ch(1, 1) == 'b');
    CHECK(hw_cursor() == 1 * VGA_WIDTH + 1);

    /* \t goes to the next multiple of 8 */
    vga_clear();
    vga_write("abc\tX");
    CHECK(ch(8, 0) == 'X');
    vga_write("\t");
    vga_get_cursor(&col, &row);
    CHECK(col == 16);

    /* \b erases and can step back into the previous line */
    vga_clear();
    vga_write("abc\b");
    CHECK(ch(2, 0) == ' ');
    vga_get_cursor(&col, &row);
    CHECK(col == 2);
    vga_write("\nX\b\b");
    vga_get_cursor(&col, &row);
    CHECK(row == 0 && col == VGA_WIDTH - 1);

    /* line wrap at column 80 */
    vga_clear();
    for (int i = 0; i < VGA_WIDTH; i++)
        vga_putc('=');
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 0);

    /* scrolling: write 30 numbered lines; the last 25 must be visible */
    vga_clear();
    for (int i = 0; i < 30; i++) {
        vga_putc((char)('A' + i % 26));
        vga_putc('\n');
    }
    /* after 30 lines + newline, line 'F'(5) is at row 0, row 24 is blank */
    CHECK(ch(0, 0) == 'A' + 6);
    CHECK(ch(0, 23) == 'A' + (29 % 26));
    CHECK(ch(0, 24) == ' ');
    vga_get_cursor(&col, &row);
    CHECK(row == VGA_HEIGHT - 1 && col == 0);
    CHECK(hw_cursor() == (VGA_HEIGHT - 1) * VGA_WIDTH);

    /* vga_set_cursor ignores out-of-range positions */
    vga_set_cursor(10, 5);
    vga_set_cursor(80, 5);
    vga_get_cursor(&col, &row);
    CHECK(col == 10 && row == 5);

    /* status line (Day 18): row 0 must survive scrolling and clearing */
    vga_clear();
    vga_write("first");
    vga_reserve_status_line();
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 0);                 /* moved off row 0 */
    vga_write_at(0, 0, "STATUS", 0x70);
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 0);                 /* cursor untouched */
    for (int i = 0; i < 40; i++)
        vga_write("scroll me\n");
    CHECK(ch(0, 0) == 'S' && ch(5, 0) == 'S');
    CHECK(vga_read_cell(0, 0) == (uint16_t)('S' | 0x70 << 8));
    CHECK(ch(0, 1) == 's');                      /* row 1 scrolled normally */
    vga_clear();
    CHECK(ch(0, 0) == 'S' && ch(0, 1) == ' ');
    vga_get_cursor(&col, &row);
    CHECK(row == 1);
    vga_write("\b");                             /* can't back into row 0 */
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 0);
    vga_put_at(80, 0, 'X', 0x07);                /* out of range: ignored */
    CHECK(vga_attr(VGA_COLOR_WHITE, VGA_COLOR_BLUE) == 0x1F);

    /* ---- Day 29: ANSI escape sequences ---------------------------- */
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    vga_write("\033[2J");                       /* clear: cursor home   */
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 0);                 /* (row 0 is the status line) */
    vga_write("\033[92mG\033[0mn");             /* bright green, reset  */
    CHECK(vga_read_cell(0, 1) == (uint16_t)('G' | 0x0A << 8));
    CHECK(vga_read_cell(1, 1) == (uint16_t)('n' | 0x07 << 8));
    vga_write("\033[31;44mR");                   /* two params: red on blue */
    CHECK(vga_read_cell(2, 1) == (uint16_t)('R' | 0x14 << 8));
    vga_write("\033[0;1;33mY\033[0m");          /* bold = the bright half */
    CHECK(vga_read_cell(3, 1) >> 8 == 0x0E);
    vga_write("\033[103mB\033[0m");             /* bright background    */
    CHECK(vga_read_cell(4, 1) >> 8 == 0xE7);
    vga_write("\033[7mV\033[0m");               /* reverse video        */
    CHECK(vga_read_cell(5, 1) >> 8 == 0x70);
    vga_get_cursor(&col, &row);
    CHECK(col == 6 && hw_cursor() == 1 * VGA_WIDTH + 6);   /* escapes take no room */

    vga_write("\033[4D");                        /* 4 left               */
    vga_get_cursor(&col, &row);
    CHECK(col == 2 && row == 1);
    vga_write("\033[K");                         /* erase to end of line */
    CHECK(ch(1, 1) == 'n' && ch(2, 1) == ' ' && ch(5, 1) == ' ');
    vga_write("\033[C");                         /* default count is 1   */
    vga_get_cursor(&col, &row);
    CHECK(col == 3);
    vga_write("\033[3D\033[D");                  /* never moves into the */
    vga_get_cursor(&col, &row);                  /* status line: stops at */
    CHECK(row == 1 && col == 0);                 /* row 1, column 0       */
    vga_write("\033[5;10H");                     /* row 5, column 10 (1-based) */
    vga_get_cursor(&col, &row);
    CHECK(row == 4 && col == 9);
    vga_write("\033[1;1H");                      /* row 1 = the status line: clamped */
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 0);
    vga_write("\033[99zQ\033xW");               /* unknown sequences are dropped */
    CHECK(ch(0, 1) == 'Q' && ch(1, 1) == 'W');

    /* ---- Day 29: boxes and fills ------------------------------------ */
    vga_fill(10, 10, 4, 2, '#', 0x1F);
    CHECK(vga_read_cell(10, 10) == (uint16_t)('#' | 0x1F << 8));
    CHECK(ch(13, 11) == '#' && ch(14, 11) != '#' && ch(10, 12) != '#');
    vga_box(20, 5, 10, 4, 0x0B, 0);              /* single lines */
    CHECK((uint8_t)ch(20, 5) == 0xDA && (uint8_t)ch(29, 5) == 0xBF);
    CHECK((uint8_t)ch(20, 8) == 0xC0 && (uint8_t)ch(29, 8) == 0xD9);
    CHECK((uint8_t)ch(25, 5) == 0xC4 && (uint8_t)ch(20, 6) == 0xB3);
    CHECK(ch(25, 6) != (char)0xC4);              /* inside left alone */
    vga_box(40, 5, 6, 3, 0x0B, 1);               /* double lines */
    CHECK((uint8_t)ch(40, 5) == 0xC9 && (uint8_t)ch(45, 7) == 0xBC);
    vga_fill(78, 24, 10, 10, '*', 0x07);         /* clipped at the edge  */
    CHECK(ch(79, 24) == '*');
    CHECK(vga_top_row() == 1);

    /* ---- Day 30: scrollback ------------------------------------------ */
    vga_clear();
    unsigned saved_before = vga_scrollback_lines();
    for (int i = 0; i < 60; i++) {               /* lines "L00".."L59"   */
        char line[8] = { 'L', (char)('0' + i / 10), (char)('0' + i % 10), '\n', 0 };
        vga_write(line);
    }
    /* rows 1..24 show 24 rows: L37..L59 and the empty last row */
    CHECK(ch(1, 1) == '3' && ch(2, 1) == '7');
    CHECK(vga_scrollback_lines() > saved_before);
    uint16_t live_cell = vga_read_cell(1, 24 - 1);
    vga_scrollback(10);                          /* look 10 lines back   */
    CHECK(ch(1, 1) == '2' && ch(2, 1) == '7');   /* now L27 is on top    */
    CHECK(ch(0, 1) == 'L' && ch(0, 24) == 'L');  /* rows L27..L50        */
    CHECK(ch(1, 24) == '5' && ch(2, 24) == '0');
    CHECK(ch(VGA_WIDTH - 2, 1) == '0');          /* " scrollback -10 "   */
    vga_scrollback(-4);
    CHECK(ch(1, 1) == '3' && ch(2, 1) == '1');   /* L31                  */
    vga_scrollback(-100);                        /* clamped: live again  */
    CHECK(ch(1, 1) == '3' && ch(2, 1) == '7' && vga_read_cell(1, 23) == live_cell);
    vga_scrollback(5);
    vga_write("Z");                              /* output: back to live */
    CHECK(ch(1, 1) == '3' && ch(2, 1) == '7' && ch(0, 24) == 'Z');
    vga_scrollback(100000);                      /* clamped to the ring  */
    CHECK(ch(0, 24) != 'Z');                     /* we really moved back */
    vga_scrollback(-100000);
    CHECK(ch(0, 24) == 'Z');

    printf("vga: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
