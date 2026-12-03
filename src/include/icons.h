/* src/include/icons.h - icons drawn from shapes, at any size (Day 37). */
#ifndef PAULOS_ICONS_H
#define PAULOS_ICONS_H

#include "gfx.h"

enum icon_id {
    ICON_TERMINAL, ICON_FOLDER, ICON_FILE, ICON_NOTEPAD, ICON_MONITOR,
    ICON_CLOCK, ICON_ABOUT, ICON_PAINT, ICON_CALC, ICON_SNAKE,
    ICON_SETTINGS, ICON_POWER, ICON_EXIT, ICON_LOGO, ICON_COUNT
};

/* Draw icon `id` in the square (x, y, size, size). */
void icon_draw(struct canvas *c, enum icon_id id, int x, int y, int size);

#endif
