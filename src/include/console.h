/* src/include/console.h - the kernel's output layer (Day 10: VGA only).
 * Tomorrow (Day 11) adds the serial port and klog(). */
#ifndef PAULOS_CONSOLE_H
#define PAULOS_CONSOLE_H

#include <stdarg.h>

void console_init(void);
void kputc(char c);
void kputs(const char *s);
int  kprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int  kvprintf(const char *fmt, va_list ap);

#endif
