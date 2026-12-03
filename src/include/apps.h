/* src/include/apps.h - the desktop's programs (Days 37-39). */
#ifndef PAULOS_APPS_H
#define PAULOS_APPS_H

void about_open(void);
void clock_open(void);
void terminal_open(void);                 /* Day 38 */
void files_open(void);
void notepad_open(const char *path);      /* NULL = a new note */
void sysmon_open(void);
void paint_open(void);                    /* Day 39 */
void calculator_open(void);
void snake_open(void);
void settings_open(void);

#endif
