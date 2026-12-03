/* src/include/cursor.h - mouse pointer sprites (Day 36). */
#ifndef PAULOS_CURSOR_H
#define PAULOS_CURSOR_H

#include "gfx.h"

enum cursor_shape { CURSOR_ARROW, CURSOR_HAND, CURSOR_MOVE, CURSOR_TEXT, CURSOR_COUNT };

#define CURSOR_W 16
#define CURSOR_H 20

/* Draw `shape` with its hot spot (the pixel that "clicks") at (x, y). */
void cursor_draw(struct canvas *c, int x, int y, enum cursor_shape shape);
/* The rectangle a cursor at (x, y) covers, hot spot included. */
struct rect cursor_bounds(int x, int y, enum cursor_shape shape);

#endif
