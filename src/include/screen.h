/* src/include/screen.h - a double-buffered graphics screen (Day 35).
 *
 * DOUBLE BUFFERING: draw the whole next frame into a BACK buffer in
 * ordinary RAM, then copy it to the framebuffer in one go (present).
 * Drawing straight onto the visible framebuffer shows every half-drawn
 * step - the background, then the window, then the text - as flicker. */
#ifndef PAULOS_SCREEN_H
#define PAULOS_SCREEN_H

#include "cursor.h"
#include "gfx.h"

int            screen_open(int width, int height);  /* graphics on, buffers ready */
void           screen_close(void);                  /* back to text, buffers freed */
struct canvas *screen_back(void);                   /* draw here...               */
struct canvas *screen_front(void);                  /* ...this is what is shown   */
void           screen_present(void);                /* back -> front, all of it   */
void           screen_present_rect(int x, int y, int w, int h);
/* Day 36: the mouse pointer, drawn on top of whatever was presented. */
void           screen_pointer(int x, int y, enum cursor_shape shape, int visible);

#endif
