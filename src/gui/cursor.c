/* src/gui/cursor.c - mouse pointer sprites (Day 36).
 *
 * A sprite is a tiny picture with TRANSPARENT pixels. We store each one
 * as text: 'X' = outline (dark), '.' = fill (white), ' ' = transparent.
 * A dark outline around a light body is visible on any background. */
#include "cursor.h"

struct sprite { int hot_x, hot_y; const char *rows[CURSOR_H]; };

static const struct sprite sprites[CURSOR_COUNT] = {
    [CURSOR_ARROW] = { 0, 0, {
        "X               ",
        "XX              ",
        "X.X             ",
        "X..X            ",
        "X...X           ",
        "X....X          ",
        "X.....X         ",
        "X......X        ",
        "X.......X       ",
        "X........X      ",
        "X.........X     ",
        "X..........X    ",
        "X......XXXXX    ",
        "X...X..X        ",
        "X..XX..X        ",
        "X.X  X..X       ",
        "XX   X..X       ",
        "X     X..X      ",
        "      X..X      ",
        "       XX       " } },
    [CURSOR_HAND] = { 5, 0, {
        "     XX         ",
        "    X..X        ",
        "    X..X        ",
        "    X..X        ",
        "    X..XXX      ",
        "    X..X..XXX   ",
        "    X..X..X..XX ",
        " XX X..X..X..X.X",
        "X..XX........X.X",
        "X...X..........X",
        " X.............X",
        "  X............X",
        "  X...........X ",
        "   X..........X ",
        "   X.........X  ",
        "    X........X  ",
        "    X........X  ",
        "    XXXXXXXXXX  ",
        "                ",
        "                " } },
    [CURSOR_MOVE] = { 8, 8, {
        "       XX       ",
        "      X..X      ",
        "     X....X     ",
        "    XXX..XXX    ",
        "  XX  X..X  XX  ",
        " X.X  X..X  X.X ",
        "X..XXXX..XXXX..X",
        "X..............X",
        "X..............X",
        "X..XXXX..XXXX..X",
        " X.X  X..X  X.X ",
        "  XX  X..X  XX  ",
        "    XXX..XXX    ",
        "     X....X     ",
        "      X..X      ",
        "       XX       ",
        "                ",
        "                ",
        "                ",
        "                " } },
    [CURSOR_TEXT] = { 4, 9, {
        "XXX XXX         ",
        "X..X..X         ",
        "XXX.XXX         ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "  X.X           ",
        "XXX.XXX         ",
        "X..X..X         ",
        "XXX XXX         ",
        "                " } },
};

void cursor_draw(struct canvas *c, int x, int y, enum cursor_shape shape)
{
    const struct sprite *s = &sprites[shape < CURSOR_COUNT ? shape : CURSOR_ARROW];
    x -= s->hot_x;
    y -= s->hot_y;
    for (int row = 0; row < CURSOR_H; row++)
        for (int col = 0; col < CURSOR_W; col++) {
            char p = s->rows[row][col];
            if (p == 'X')
                gfx_pixel(c, x + col, y + row, 0x101018);
            else if (p == '.')
                gfx_pixel(c, x + col, y + row, 0xFFFFFF);
        }
}

struct rect cursor_bounds(int x, int y, enum cursor_shape shape)
{
    const struct sprite *s = &sprites[shape < CURSOR_COUNT ? shape : CURSOR_ARROW];
    struct rect r = { x - s->hot_x, y - s->hot_y, CURSOR_W, CURSOR_H };
    return r;
}
