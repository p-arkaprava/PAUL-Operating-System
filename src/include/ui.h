/* src/include/ui.h - the look of the desktop, and small widgets (Day 37). */
#ifndef PAULOS_UI_H
#define PAULOS_UI_H

#include "gfx.h"
#include "wm.h"

struct ui_style {
    int      dark;
    uint32_t accent, accent_light, accent_dark;
    uint32_t win_bg, panel, text, text_dim, border, selection;
    uint32_t title_top, title_bottom, title_text;          /* inactive windows */
};
extern struct ui_style ui;

void ui_set_dark(int dark);
void ui_set_accent(uint32_t accent);

/* Is the mouse event inside the rectangle? */
int  ui_hit(const struct wm_mouse *m, int x, int y, int w, int h);
/* Is the pointer over (x, y, w, h) of the window's content right now? */
int  ui_hover(const struct window *win, int x, int y, int w, int h);

void ui_button(struct canvas *c, int x, int y, int w, int h, const char *label,
               int hover, int primary);
void ui_text_center(struct canvas *c, int x, int y, int w, const char *s, uint32_t color);
void ui_text_shadow(struct canvas *c, int x, int y, const char *s, uint32_t color);
void ui_progress(struct canvas *c, int x, int y, int w, int h, unsigned value,
                 unsigned max, uint32_t color);
void ui_panel(struct canvas *c, int x, int y, int w, int h);
void ui_text_clipped(struct canvas *c, int x, int y, int max_w, const char *s, uint32_t color);

#endif
