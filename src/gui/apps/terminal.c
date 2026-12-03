/* src/gui/apps/terminal.c - the shell, in a window (Day 38).
 *
 * Nothing about the shell changes. Every command still prints with
 * kprintf -> the VGA driver -> the 80x25 cells, which since Day 34 point
 * at a SHADOW buffer while graphics are on. This window just draws those
 * cells as pixels: each cell is a character + an attribute byte, the
 * attribute's colours are looked up in the VGA palette (the theme), the
 * character's shape comes from the VGA font. A terminal emulator, in
 * about a hundred lines.
 *
 * The line being typed is the window's own (a few keys); Enter hands it
 * to the shell (monitor_exec), exactly as kreadline would. */
#include "apps.h"
#include "keymap.h"
#include "monitor.h"
#include "string.h"
#include "timer.h"
#include "ui.h"
#include "vga.h"
#include "wm.h"
#include "console.h"

#define ROWS    (VGA_HEIGHT - 1)        /* row 0 is the status bar: skip it */
#define PAD     6
#define W       (VGA_WIDTH * 8 + 2 * PAD)
#define H       (ROWS * 16 + 2 * PAD)

/* Commands that take over the screen or the keyboard themselves. */
static const char *const not_here[] = { "edit", "gfxtest", "gfxdemo", "mousetest", "gui",
                                        "showkeys" };

static char     line[128];
static unsigned len, browse;           /* browse: how far back in history */

static void prompt(void)
{
    char p[96];
    monitor_prompt(p, sizeof p);
    kputs(p);
}

static void erase_line(void)
{
    for (unsigned i = 0; i < len; i++)
        kputs("\b \b");
    len = 0;
}

static void set_line(const char *s)
{
    erase_line();
    while (*s && len < sizeof line - 1) {
        line[len++] = *s;
        kputc(*s++);
    }
}

static int blocked(const char *cmd)
{
    size_t n = 0;
    while (cmd[n] && cmd[n] != ' ')
        n++;
    for (unsigned i = 0; i < sizeof not_here / sizeof not_here[0]; i++)
        if (strlen(not_here[i]) == n && strncmp(cmd, not_here[i], n) == 0)
            return 1;
    return 0;
}

static void enter(void)
{
    line[len] = '\0';
    kputc('\n');
    const char *p = line;
    while (*p == ' ')
        p++;
    if (blocked(p))
        kprintf("\033[93m%.*s\033[0m needs the whole screen: leave the desktop first "
                "(start menu > Terminal)\n", (int)strcspn(p, " "), p);
    else if (*p)
        monitor_exec(line, sizeof line);
    len = 0;
    browse = 0;
    prompt();
}

static void key(struct window *w, int k)
{
    (void)w;
    if (k == '\n' || k == '\r') {
        enter();
    } else if (k == '\b' || k == 0x7F) {
        if (len) {
            len--;
            kputs("\b \b");
        }
    } else if (k == 3) {                              /* Ctrl-C */
        kputs("^C\n");
        len = 0;
        prompt();
    } else if (k == 12) {                             /* Ctrl-L */
        char clear[] = "clear";
        monitor_exec(clear, sizeof clear);
        len = 0;
        prompt();
    } else if (k == KEY_UP || k == KEY_DOWN) {
        if (k == KEY_UP && monitor_history(browse + 1))
            browse++;
        else if (k == KEY_DOWN && browse > 0)
            browse--;
        set_line(browse ? monitor_history(browse) : "");
    } else if (k >= ' ' && k <= '~' && len < sizeof line - 1) {
        line[len++] = (char)k;
        kputc((char)k);
    }
}

static void paint(struct window *w, struct canvas *c)
{
    (void)w;
    uint32_t pal[16];
    for (uint8_t i = 0; i < 16; i++) {
        uint8_t r, g, b;
        vga_get_rgb(i, &r, &g, &b);
        pal[i] = RGB(r, g, b);
    }
    gfx_fill(c, 0, 0, c->w, c->h, pal[0]);
    const volatile uint16_t *cells = vga_cells();
    for (int row = 0; row < ROWS; row++)
        for (int col = 0; col < VGA_WIDTH; col++) {
            uint16_t cell = cells[(row + 1) * VGA_WIDTH + col];
            uint8_t ch = cell & 0xFF, fg = cell >> 8 & 0x0F, bg = cell >> 12;
            int x = PAD + col * 8, y = PAD + row * 16;
            if (bg)
                gfx_fill(c, x, y, 8, 16, pal[bg]);
            if (ch && ch != ' ')
                gfx_char(c, x, y, ch, pal[fg]);
        }
    /* the cursor: a blinking block, only in the focused window */
    size_t cx, cy;
    vga_get_cursor(&cx, &cy);
    if (wm_focused() == w && timer_uptime_ms() / 500 % 2 == 0 && cy >= 1)
        gfx_fill_alpha(c, PAD + (int)cx * 8, PAD + ((int)cy - 1) * 16 + 12, 8, 3, pal[7], 220);
}

static int tick(struct window *w, uint64_t now)
{
    (void)w;
    static uint64_t last;
    if (now / 500 != last) {               /* blink the cursor, see new output */
        last = now / 500;
        return 1;
    }
    return 0;
}

static void on_close(struct window *w)
{
    (void)w;
    kputc('\n');
}

void terminal_open(void)
{
    struct window *w = wm_open("terminal", "Terminal", ICON_TERMINAL, W, H);
    if (!w)
        return;
    w->bg = 1;                                   /* almost black: drawn by paint */
    w->cursor = CURSOR_TEXT;
    w->paint = paint;
    w->key = key;
    w->tick = tick;
    w->close = on_close;
    len = 0;
    browse = 0;
    prompt();
}
