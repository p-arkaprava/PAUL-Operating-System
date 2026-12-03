/* src/include/desktop.h - wallpaper, desktop icons, taskbar, start menu (Day 37). */
#ifndef PAULOS_DESKTOP_H
#define PAULOS_DESKTOP_H

#include <stdint.h>
#include "cursor.h"
#include "gfx.h"
#include "icons.h"
#include "mouse.h"

int  desktop_init(int width, int height);
void desktop_free(void);
void desktop_draw_back(struct canvas *c);   /* wallpaper and icons: under windows   */
void desktop_draw_front(struct canvas *c);  /* taskbar, menus, toast: over windows  */
int  desktop_overlay_mouse(const struct mouse_event *ev);  /* 1 = taskbar/menu took it */
void desktop_mouse(const struct mouse_event *ev, int double_click);
int  desktop_key(int key);                   /* 1 = used (Esc closes a menu)        */
int  desktop_tick(uint64_t now_ms);          /* 1 = needs repainting                */
int  desktop_cursor(int x, int y, enum cursor_shape *shape);  /* 1 = has an opinion */
void desktop_toast(const char *message);

int         desktop_wallpaper(void);
int         desktop_wallpaper_count(void);
const char *desktop_wallpaper_name(int i);
void        desktop_set_wallpaper(int i);
void        desktop_draw_wallpaper(struct canvas *c, int i);  /* any size: thumbnails */

/* What to do after leaving the desktop. */
enum desktop_exit { EXIT_TO_SHELL, EXIT_REBOOT, EXIT_SHUTDOWN };
enum desktop_exit desktop_exit_action(void);

/* ---- the apps ------------------------------------------------------------- */
struct app {
    const char  *id, *name, *desc;
    enum icon_id icon;
    void       (*launch)(void);
    int          multi;             /* may have several windows          */
};
extern const struct app app_list[];
extern const int        app_count;
const struct app *app_find(const char *id);
void              app_launch(const struct app *a);

#endif
