/* src/include/splash.h - the welcome screen (Day 29). */
#ifndef PAULOS_SPLASH_H
#define PAULOS_SPLASH_H

void splash_logo(void);       /* the big PAUL OS logo, as text lines  */
void splash_welcome(void);    /* clear the screen, logo + welcome box */

/* Print text padded to `width` visible columns: ANSI escapes take no
 * room on screen, so they are not counted. */
void print_padded(const char *s, unsigned width);

#endif
