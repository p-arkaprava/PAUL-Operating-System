/* src/include/console.h - the kernel's output layer.
 *
 *   kprintf / klog
 *        |
 *     kputc  ----------> vga_putc     (what you see in the QEMU window)
 *        \-------------> serial_putc  (what you see in your terminal / log)
 */
#ifndef PAULOS_CONSOLE_H
#define PAULOS_CONSOLE_H

#include <stdarg.h>
#include <stdint.h>

enum log_level {
    LOG_DEBUG,
    LOG_INFO,
    LOG_OK,
    LOG_WARN,
    LOG_ERROR,
};

void console_init(void);       /* VGA + serial                         */
int  console_has_serial(void);
void kputc(char c);
void kputs(const char *s);     /* no automatic newline                 */
int  kprintf(const char *fmt, ...)  __attribute__((format(printf, 1, 2)));
int  kvprintf(const char *fmt, va_list ap);

void     console_dmesg(void);        /* replay the kernel log (dmesg)  */
uint32_t console_log_bytes(void);    /* bytes logged since boot        */
void     console_log_boot_done(void);/* from now on, only klog is kept  */

#include <stddef.h>
/* Day 31: send kputc output into a buffer instead of the screen
 * (shell redirection). end() returns a kmalloc'd buffer (or NULL). */
void     console_capture_begin(void);
char    *console_capture_end(size_t *len);

void klog(enum log_level level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void klog_set_min_level(enum log_level level);

#endif
