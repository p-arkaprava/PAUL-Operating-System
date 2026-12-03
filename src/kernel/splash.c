/* src/kernel/splash.c - the welcome screen (Day 29).
 *
 * The logo is drawn with code page 437 BLOCK characters (0xDB), two per
 * "pixel" because a text cell is twice as tall as it is wide. Every pixel
 * also casts a shadow one cell down and to the right, in a shade
 * character (0xB1): the cheapest 3-D effect there is.
 *
 * Everything is printed with kprintf, line by line, so the serial
 * terminal gets the same logo (as UTF-8 blocks) in the same colours. */
#include <stdint.h>
#include "console.h"
#include "format.h"
#include "pmm.h"
#include "splash.h"
#include "statusbar.h"
#include "string.h"
#include "theme.h"
#include "version.h"
#include "vga.h"

#define GLYPH_H 5
static const struct { char c; const char *rows[GLYPH_H]; } glyphs[] = {
    { 'P', { "#### ", "#   #", "#### ", "#    ", "#    " } },
    { 'A', { " ### ", "#   #", "#####", "#   #", "#   #" } },
    { 'U', { "#   #", "#   #", "#   #", "#   #", " ### " } },
    { 'L', { "#    ", "#    ", "#    ", "#    ", "#####" } },
    { 'O', { " ### ", "#   #", "#   #", "#   #", " ### " } },
    { 'S', { " ####", "#    ", " ### ", "    #", "#### " } },
};

#define LOGO_W 78
#define LOGO_H (GLYPH_H + 1)            /* + one row of shadow */
enum { EMPTY, INK_A, INK_B, SHADOW };

static void plot_word(uint8_t grid[LOGO_H][LOGO_W], const char *word,
                      unsigned x, uint8_t ink)
{
    for (; *word; word++) {
        if (*word == ' ') {
            x += 6;
            continue;
        }
        for (unsigned g = 0; g < sizeof glyphs / sizeof glyphs[0]; g++) {
            if (glyphs[g].c != *word)
                continue;
            for (unsigned r = 0; r < GLYPH_H; r++)
                for (unsigned c = 0; c < 5; c++)
                    if (glyphs[g].rows[r][c] == '#') {
                        grid[r][x + 2 * c] = ink;
                        grid[r][x + 2 * c + 1] = ink;
                    }
        }
        x += 12;
    }
}

void splash_logo(void)
{
    static const uint8_t ink_a[GLYPH_H] = {      /* PAUL: cyan -> blue    */
        VGA_COLOR_LIGHT_CYAN, VGA_COLOR_LIGHT_CYAN, VGA_COLOR_CYAN,
        VGA_COLOR_LIGHT_BLUE, VGA_COLOR_LIGHT_BLUE };
    static const uint8_t ink_b[GLYPH_H] = {      /* OS: yellow -> red     */
        VGA_COLOR_YELLOW, VGA_COLOR_YELLOW, VGA_COLOR_BROWN,
        VGA_COLOR_LIGHT_RED, VGA_COLOR_LIGHT_RED };
    uint8_t grid[LOGO_H][LOGO_W];
    memset(grid, EMPTY, sizeof grid);

    plot_word(grid, "PAUL", 2, INK_A);
    plot_word(grid, "OS", 2 + 4 * 12 + 4, INK_B);

    /* shadows: down one row, right one column, only where there is no ink */
    for (int r = LOGO_H - 2; r >= 0; r--)
        for (int c = LOGO_W - 2; c >= 0; c--)
            if ((grid[r][c] == INK_A || grid[r][c] == INK_B) &&
                grid[r + 1][c + 1] == EMPTY)
                grid[r + 1][c + 1] = SHADOW;

    uint8_t saved = vga_get_color();
    uint8_t bg = saved >> 4;
    for (unsigned r = 0; r < LOGO_H; r++) {
        unsigned last = 0;                       /* don't print trailing blanks */
        for (unsigned c = 0; c < LOGO_W; c++)
            if (grid[r][c] != EMPTY)
                last = c + 1;
        for (unsigned c = 0; c < last; c++) {
            switch (grid[r][c]) {
            case INK_A:  vga_set_color(ink_a[r], bg);            kputc(CP437_BLOCK);  break;
            case INK_B:  vga_set_color(ink_b[r], bg);            kputc(CP437_BLOCK);  break;
            case SHADOW: vga_set_color(VGA_COLOR_DARK_GREY, bg); kputc(CP437_MEDIUM); break;
            default:     kputc(' ');                                                 break;
            }
        }
        vga_set_attr(saved);
        kputc('\n');
    }
}

/* Visible width of a string: skip ESC [ ... final-letter sequences. */
static unsigned visible_len(const char *s)
{
    unsigned n = 0;
    while (*s) {
        if (*s == '\033') {
            s++;
            if (*s == '[')
                s++;
            while (*s && !(*s >= 0x40 && *s <= 0x7E))
                s++;
            if (*s)
                s++;
            continue;
        }
        n++;
        s++;
    }
    return n;
}

void print_padded(const char *s, unsigned width)
{
    kputs(s);
    for (unsigned n = visible_len(s); n < width; n++)
        kputc(' ');
}

#define BOX_W 74                              /* inside width: 2+1+74+1 = 78 columns */

static void box_edge(char left, char right)
{
    kputs("  \033[94m");
    kputc(left);
    for (unsigned i = 0; i < BOX_W; i++)
        kputc('\xCD');
    kputc(right);
    kputs("\033[0m\n");
}

static void box_row(const char *text)
{
    kputs("  \033[94m\xBA\033[0m ");
    print_padded(text, BOX_W - 2);
    kputs(" \033[94m\xBA\033[0m\n");
}

void splash_welcome(void)
{
    char line[160];
    unsigned h, m, s;

    kputs("\033[2J");                          /* clear (ANSI, both screens) */
    kputc('\n');
    splash_logo();
    kputs("     \033[90ma hobby operating system, written from scratch, "
          "one day at a time\033[0m\n\n");

    statusbar_time_of_day(&h, &m, &s);
    box_edge('\xC9', '\xBB');
    ksnprintf(line, sizeof line,
              "\033[93m\x04\033[0m Paul OS \033[96m%s\033[0m   "
              "\033[93m\x04\033[0m %u MiB RAM   "
              "\033[93m\x04\033[0m theme \033[95m%s\033[0m   "
              "\033[93m\x04\033[0m %02u:%02u",
              PAULOS_VERSION, (unsigned)(pmm_total_frames() / 256),
              theme_current()->name, h, m);
    box_row(line);
    box_row("");
    box_row("Try:  \033[92mhelp\033[0m   \033[92mls\033[0m   "
            "\033[92mcat /readme.txt\033[0m   \033[92mtheme ocean\033[0m   "
            "\033[92mcolors\033[0m   \033[95mgui\033[0m \033[90m(desktop)\033[0m");
    box_row("\033[90mTab completes, Up/Down = history, PgUp/PgDn = scroll back\033[0m");
    box_edge('\xC8', '\xBC');
    kputc('\n');
}
