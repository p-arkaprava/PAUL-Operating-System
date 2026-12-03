/* src/gui/icons.c - icons drawn from shapes (Day 37).
 *
 * No image files: every icon is a few rounded rectangles, circles and
 * lines, designed on a 48 x 48 grid. S(v) scales a design coordinate to
 * the size asked for, so one drawing gives a 48-pixel desktop icon, a
 * 24-pixel menu icon and a 16-pixel title-bar icon. */
#include "gfx.h"
#include "icons.h"

#define S(v)  ((v) * sz / 48)
#define X(v)  (x + S(v))
#define Y(v)  (y + S(v))
#define R(x0, y0, w, h, r, col)  gfx_round_rect(c, X(x0), Y(y0), S(w), S(h), S(r), col)
#define F(x0, y0, w, h, col)     gfx_fill(c, X(x0), Y(y0), S(w) ? S(w) : 1, S(h) ? S(h) : 1, col)
#define CIRCLE(cx, cy, r, col)   gfx_fill_circle(c, X(cx), Y(cy), S(r), col)

static void line(struct canvas *c, int x, int y, int sz, int x0, int y0, int x1, int y1,
                 int width, uint32_t col)
{
    int w = S(width);
    if (w <= 1)
        gfx_line(c, X(x0), Y(y0), X(x1), Y(y1), col);
    else
        gfx_thick_line(c, X(x0), Y(y0), X(x1), Y(y1), w, col);
}

/* A rounded "tile" with a soft vertical gradient: the base of app icons. */
static void tile(struct canvas *c, int x, int y, int sz, uint32_t top, uint32_t bottom)
{
    gfx_round_gradient(c, X(2), Y(2), S(44), S(44), S(10), top, bottom);
    gfx_round_rect_outline(c, X(2), Y(2), S(44), S(44), S(10), gfx_lighten(bottom, -30));
}

static void icon_terminal(struct canvas *c, int x, int y, int sz)
{
    tile(c, x, y, sz, RGB(52, 58, 76), RGB(24, 27, 38));
    F(2, 12, 44, 1, RGB(70, 78, 100));
    CIRCLE(8, 7, 2, 0xFF5F57);
    CIRCLE(14, 7, 2, 0xFEBC2E);
    CIRCLE(20, 7, 2, 0x28C840);
    line(c, x, y, sz, 10, 19, 18, 26, 3, 0x7EE08A);
    line(c, x, y, sz, 18, 26, 10, 33, 3, 0x7EE08A);
    F(21, 32, 13, 3, 0xD8DEE9);
}

static void icon_folder(struct canvas *c, int x, int y, int sz)
{
    R(3, 8, 18, 10, 3, RGB(230, 160, 40));          /* the tab */
    R(3, 12, 42, 30, 4, RGB(240, 176, 52));         /* back */
    R(3, 17, 42, 26, 4, RGB(255, 206, 84));         /* front */
    F(5, 18, 38, 1, RGB(255, 226, 140));            /* highlight */
}

static void page(struct canvas *c, int x, int y, int sz, uint32_t paper)
{
    R(8, 3, 32, 42, 3, RGB(150, 156, 170));
    R(9, 4, 30, 40, 3, paper);
    /* folded corner */
    for (int i = 0; i < S(9); i++)
        gfx_hline(c, X(39) - S(9) + i, Y(4) + i, S(9) - i, RGB(220, 224, 232));
}

static void icon_file(struct canvas *c, int x, int y, int sz)
{
    page(c, x, y, sz, 0xFFFFFF);
    for (int i = 0; i < 5; i++)
        F(14, 16 + i * 5, i == 4 ? 12 : 20, 2, RGB(170, 178, 196));
}

static void icon_notepad(struct canvas *c, int x, int y, int sz)
{
    page(c, x, y, sz, RGB(255, 250, 225));
    for (int i = 0; i < 5; i++)
        F(14, 15 + i * 5, i == 4 ? 10 : 18, 2, RGB(90, 130, 220));
    line(c, x, y, sz, 26, 40, 42, 20, 5, RGB(255, 140, 60));       /* pencil */
    line(c, x, y, sz, 40, 22, 42, 20, 5, RGB(240, 100, 110));
    CIRCLE(26, 40, 2, RGB(60, 60, 70));
}

static void icon_monitor(struct canvas *c, int x, int y, int sz)
{
    tile(c, x, y, sz, RGB(40, 64, 120), RGB(20, 32, 70));
    static const int bars[] = { 14, 22, 10, 28, 18 };
    for (int i = 0; i < 5; i++)
        R(9 + i * 6, 38 - bars[i], 4, bars[i], 1,
          gfx_mix(0x5FD7E8, 0x7EE08A, (unsigned)i, 4));
    line(c, x, y, sz, 8, 30, 18, 20, 2, 0xFFD866);
    line(c, x, y, sz, 18, 20, 26, 26, 2, 0xFFD866);
    line(c, x, y, sz, 26, 26, 40, 10, 2, 0xFFD866);
}

static void icon_clock(struct canvas *c, int x, int y, int sz)
{
    CIRCLE(24, 24, 21, RGB(60, 70, 96));
    CIRCLE(24, 24, 19, 0xFFFFFF);
    for (int h = 0; h < 12; h++) {
        int a = h * 30;
        int x0 = 24 * 1024 + gfx_sin(a) * 16, y0 = 24 * 1024 - gfx_cos(a) * 16;
        CIRCLE(x0 / 1024, y0 / 1024, h % 3 ? 0 : 1, RGB(60, 70, 96));
    }
    line(c, x, y, sz, 24, 24, 24, 12, 3, RGB(40, 44, 60));
    line(c, x, y, sz, 24, 24, 33, 28, 3, RGB(40, 44, 60));
    line(c, x, y, sz, 24, 26, 14, 34, 1, RGB(230, 70, 70));
    CIRCLE(24, 24, 2, RGB(230, 70, 70));
}

static void icon_about(struct canvas *c, int x, int y, int sz)
{
    CIRCLE(24, 24, 21, RGB(43, 96, 222));
    CIRCLE(24, 24, 18, RGB(70, 126, 240));
    CIRCLE(24, 13, 3, 0xFFFFFF);
    R(21, 19, 6, 18, 2, 0xFFFFFF);
    F(18, 19, 5, 3, 0xFFFFFF);
    F(18, 35, 12, 3, 0xFFFFFF);
}

static void icon_paint(struct canvas *c, int x, int y, int sz)
{
    CIRCLE(22, 26, 19, RGB(225, 200, 160));
    CIRCLE(22, 26, 17, RGB(245, 225, 190));
    CIRCLE(13, 22, 4, 0xFF6B6B);
    CIRCLE(20, 14, 4, 0xFFD866);
    CIRCLE(30, 15, 4, 0x7EE08A);
    CIRCLE(12, 32, 4, 0x6C9EF8);
    CIRCLE(29, 35, 4, RGB(205, 178, 135));              /* the thumb hole */
    line(c, x, y, sz, 34, 30, 45, 4, 4, RGB(120, 80, 50));     /* brush */
    line(c, x, y, sz, 33, 32, 36, 26, 5, RGB(200, 60, 120));
}

static void icon_calc(struct canvas *c, int x, int y, int sz)
{
    R(7, 2, 34, 44, 6, RGB(60, 66, 84));
    R(11, 6, 26, 10, 2, RGB(170, 220, 180));
    F(25, 9, 9, 2, RGB(40, 80, 50));
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++)
            R(11 + k * 9, 20 + r * 8, 7, 6, 2,
              k == 2 ? RGB(255, 159, 67) : RGB(200, 206, 220));
}

static void icon_snake(struct canvas *c, int x, int y, int sz)
{
    tile(c, x, y, sz, RGB(40, 120, 70), RGB(20, 70, 40));
    static const int body[][2] = { {10, 34}, {16, 34}, {22, 34}, {22, 28}, {22, 22},
                                   {28, 22}, {34, 22}, {34, 16} };
    for (unsigned i = 0; i < 8; i++)
        R(body[i][0] - 3, body[i][1] - 3, 7, 7, 2, i == 7 ? 0xB6F09C : 0x7EE08A);
    CIRCLE(35, 15, 1, 0x103010);
    CIRCLE(13, 13, 3, 0xFF6B6B);                         /* the apple */
    F(13, 9, 1, 2, RGB(120, 80, 40));
}

static void icon_settings(struct canvas *c, int x, int y, int sz)
{
    uint32_t steel = RGB(120, 130, 150), light = RGB(160, 170, 190);
    for (int a = 0; a < 360; a += 45) {                  /* 8 teeth */
        int tx = 24 * 1024 + gfx_sin(a) * 17, ty = 24 * 1024 - gfx_cos(a) * 17;
        CIRCLE(tx / 1024, ty / 1024, 5, steel);
    }
    CIRCLE(24, 24, 16, steel);
    CIRCLE(24, 24, 13, light);
    CIRCLE(24, 24, 6, RGB(60, 66, 84));
}

static void icon_power(struct canvas *c, int x, int y, int sz)
{
    CIRCLE(24, 24, 21, RGB(220, 70, 70));
    gfx_circle(c, X(24), Y(25), S(12), 0xFFFFFF);
    gfx_circle(c, X(24), Y(25), S(12) - 1, 0xFFFFFF);
    F(20, 8, 8, 12, RGB(220, 70, 70));
    R(22, 9, 4, 16, 2, 0xFFFFFF);
}

static void icon_exit(struct canvas *c, int x, int y, int sz)
{
    tile(c, x, y, sz, RGB(30, 30, 30), RGB(10, 10, 10));
    F(10, 16, 8, 2, RGB(200, 200, 200));
    F(10, 22, 20, 2, RGB(200, 200, 200));
    F(10, 28, 14, 2, RGB(200, 200, 200));
    F(10, 34, 6, 2, 0x7EE08A);
    F(18, 34, 4, 2, 0x7EE08A);
}

static void icon_logo(struct canvas *c, int x, int y, int sz)
{
    for (int i = 0; i <= S(22); i++) {                   /* a diamond */
        int half = i;
        uint32_t col = gfx_mix(0x5FD7E8, 0x6C9EF8, (unsigned)i, (unsigned)S(22));
        gfx_hline(c, X(24) - half, Y(2) + i, 2 * half + 1, gfx_lighten(col, 20));
        gfx_hline(c, X(24) - half, Y(46) - i, 2 * half + 1, col);
    }
    CIRCLE(24, 24, 6, 0xFFFFFF);
}

void icon_draw(struct canvas *c, enum icon_id id, int x, int y, int size)
{
    static void (*const draw[ICON_COUNT])(struct canvas *, int, int, int) = {
        [ICON_TERMINAL] = icon_terminal, [ICON_FOLDER] = icon_folder,
        [ICON_FILE] = icon_file,         [ICON_NOTEPAD] = icon_notepad,
        [ICON_MONITOR] = icon_monitor,   [ICON_CLOCK] = icon_clock,
        [ICON_ABOUT] = icon_about,       [ICON_PAINT] = icon_paint,
        [ICON_CALC] = icon_calc,         [ICON_SNAKE] = icon_snake,
        [ICON_SETTINGS] = icon_settings, [ICON_POWER] = icon_power,
        [ICON_EXIT] = icon_exit,         [ICON_LOGO] = icon_logo,
    };
    if ((unsigned)id < ICON_COUNT && draw[id])
        draw[id](c, x, y, size);
}
