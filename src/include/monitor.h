/* src/include/monitor.h - interactive kernel monitor. */
#ifndef PAULOS_MONITOR_H
#define PAULOS_MONITOR_H

#include "multiboot.h"

void monitor_run(const struct multiboot_info *mbi) __attribute__((noreturn));

#endif
