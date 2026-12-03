/* src/include/theme.h - colour themes for the text console (Day 29).
 *
 * A theme does not change which colour NUMBER the code asks for: the
 * prompt is still "light green", the status bar still "blue". It changes
 * what RGB value each number shows, by reprogramming the VGA DAC. That is
 * PALETTE INDIRECTION: one table change recolours everything on screen
 * at once, without rewriting a single character cell. */
#ifndef PAULOS_THEME_H
#define PAULOS_THEME_H

#include <stdint.h>

struct theme {
    const char *name;
    const char *description;
    uint8_t     rgb[16][3];          /* colour 0-15 -> red, green, blue */
};

void                theme_init(void);            /* identity palette + default */
int                 theme_set(const char *name); /* 0 ok, -1 unknown name       */
const struct theme *theme_current(void);
unsigned            theme_count(void);
const struct theme *theme_get(unsigned i);
const struct theme *theme_find(const char *name);

#endif
