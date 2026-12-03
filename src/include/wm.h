/* src/include/wm.h - the window manager (Day 37).
 *
 * A WINDOW is a rectangle on the screen with a title bar the WM draws,
 * and CONTENT the app draws. Apps never touch the screen: they get
 * callbacks -
 *   paint  "draw your content into this canvas" ((0,0) = content corner)
 *   mouse  a click, drag, wheel or move over (or captured by) the window
 *   key    a key, when the window has the focus
 *   tick   called every frame; return 1 to be repainted (clocks, games)
 *   close  free your data
 * Painting is the PAINTER'S ALGORITHM: wallpaper, then every window from
 * the bottom of the stack to the top, each covering what lies below. */
#ifndef PAULOS_WM_H
#define PAULOS_WM_H

#include <stdint.h>
#include "cursor.h"
#include "gfx.h"
#include "icons.h"

#define WM_TITLE_H     32
#define WM_TASKBAR_H   44
#define WM_MAX_WINDOWS 16

#define WIN_RESIZABLE  0x01
#define WIN_MINIMIZED  0x02
#define WIN_MAXIMIZED  0x04

struct wm_mouse {
    int     x, y;              /* relative to the content's corner     */
    uint8_t buttons;           /* MOUSE_LEFT | ... held now            */
    uint8_t pressed, released; /* changed in this event                */
    int     wheel;
    int     double_click;      /* this press was the second of two     */
};

struct window;
typedef void (*wm_paint_fn)(struct window *w, struct canvas *c);
typedef void (*wm_mouse_fn)(struct window *w, const struct wm_mouse *m);
typedef void (*wm_key_fn)(struct window *w, int key);
typedef int  (*wm_tick_fn)(struct window *w, uint64_t now_ms);
typedef void (*wm_close_fn)(struct window *w);

struct window {
    int          x, y, w, h;   /* the whole frame, on the screen       */
    char         title[48];
    enum icon_id icon;
    int          flags;
    int          min_w, min_h;
    struct rect  restore;      /* the frame before maximizing          */
    const char  *app;          /* which app (one window each, usually) */
    uint32_t     bg;           /* content background, 0 = theme's      */
    enum cursor_shape cursor;  /* pointer over the content             */
    wm_paint_fn  paint;
    wm_mouse_fn  mouse;
    wm_key_fn    key;
    wm_tick_fn   tick;
    wm_close_fn  close;
    void        *data;         /* the app's own state                  */
};

/* Open a window with a content area of cw x ch (placed in a cascade). */
struct window *wm_open(const char *app, const char *title, enum icon_id icon, int cw, int ch);
void           wm_close(struct window *w);
void           wm_focus(struct window *w);        /* raise, un-minimize */
struct window *wm_focused(void);
struct window *wm_find(const char *app);
void           wm_set_title(struct window *w, const char *title);
void           wm_content(const struct window *w, struct rect *r); /* on screen */
void           wm_invalidate(void);               /* repaint soon       */
void           wm_toast(const char *message);     /* a short notice     */
int            wm_screen_w(void);
int            wm_screen_h(void);
int            wm_window_count(void);
struct window *wm_window_at(int i);               /* 0 = bottom         */
void           wm_mouse_pos(const struct window *w, int *x, int *y); /* content coords */
uint64_t       wm_frame_count(void);
void           wm_quit(void);                     /* leave the desktop  */
/* The desktop; 0 = ok. `startup` (may be NULL) runs once the desktop is
 * ready, e.g. to open a first window. */
int            wm_run(void (*startup)(void));
int            wm_running(void);
unsigned       wm_cpu_load(void);                 /* % busy, last 0.5 s */

#endif
