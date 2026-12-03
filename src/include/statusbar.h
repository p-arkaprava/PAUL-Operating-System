/* src/include/statusbar.h - the top line of the screen (Days 18, 29). */
#ifndef PAULOS_STATUSBAR_H
#define PAULOS_STATUSBAR_H

#include <stdint.h>

void statusbar_init(void);                 /* reserve row 0, draw the label  */
void statusbar_start_clock(void);          /* read the RTC, hook the timer   */
void statusbar_time_of_day(unsigned *h, unsigned *m, unsigned *s);
uint32_t statusbar_seconds(void);          /* seconds since midnight     */

#endif
