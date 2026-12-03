/* src/include/monitor.h - interactive kernel monitor. */
#ifndef PAULOS_MONITOR_H
#define PAULOS_MONITOR_H

#include "multiboot.h"

void monitor_run(const struct multiboot_info *mbi) __attribute__((noreturn));

/* Week 6: the shell, for the desktop's Terminal window. */
#include <stddef.h>
void        monitor_prompt(char *buf, size_t size);      /* "paul@os ~ > " (ANSI) */
void        monitor_exec(char *line, size_t size);       /* history + run it      */
const char *monitor_history(unsigned back);              /* 1 = the last command  */

#endif
