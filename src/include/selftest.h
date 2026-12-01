/* src/include/selftest.h - in-kernel tests, run with the "test" boot option. */
#ifndef PAULOS_SELFTEST_H
#define PAULOS_SELFTEST_H

#include "multiboot.h"

int  selftest_run(const struct multiboot_info *mbi);   /* returns #failures */
void qemu_exit(uint32_t code) __attribute__((noreturn));

#endif
