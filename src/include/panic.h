/* src/include/panic.h - stop the kernel with a useful report. */
#ifndef PAULOS_PANIC_H
#define PAULOS_PANIC_H

__attribute__((noreturn, format(printf, 3, 4)))
void panic_at(const char *file, int line, const char *fmt, ...);

void print_stack_trace(void);

/* __FILE__ and __LINE__ are filled in by the preprocessor at the place
 * where panic() is WRITTEN, which is exactly what we want to print. */
#define panic(...) panic_at(__FILE__, __LINE__, __VA_ARGS__)

/* #cond turns the expression into a string: kassert(x > 0) prints "x > 0". */
#define kassert(cond)                                                    \
    do {                                                                 \
        if (!(cond))                                                     \
            panic_at(__FILE__, __LINE__, "assertion failed: %s", #cond); \
    } while (0)

#endif
