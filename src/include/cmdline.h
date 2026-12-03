/* src/include/cmdline.h - the kernel command line (boot options). */
#ifndef PAULOS_CMDLINE_H
#define PAULOS_CMDLINE_H

#include "multiboot.h"

/* The command line string, or "" if the bootloader gave none. */
const char *multiboot_cmdline(const struct multiboot_info *mbi);

/* 1 if 'word' is one of the space-separated words of 'cmdline'. */
int cmdline_has(const char *cmdline, const char *word);

/* Day 33: "key=value" options. Copies value into buf and returns 1 if
 * the command line has key=...; e.g. cmdline_value(c, "theme", ...). */
int cmdline_value(const char *cmdline, const char *key, char *buf, unsigned size);

#endif
