/* src/include/setjmp.h - non-local jumps for the kernel (see setjmp.asm). */
#ifndef PAULOS_SETJMP_H
#define PAULOS_SETJMP_H

#include <stdint.h>

struct kjmp_buf {
    uint32_t ebx, esi, edi, ebp, esp, eip, eflags;
};

/* returns_twice tells GCC that this call may "return" again later, so it
 * must not keep values in registers across it that klongjmp would not
 * restore. Local variables you CHANGE between ksetjmp and klongjmp and
 * read afterwards must still be 'volatile' - exactly like C's setjmp. */
int  ksetjmp(struct kjmp_buf *jb) __attribute__((returns_twice));
void klongjmp(struct kjmp_buf *jb, int value) __attribute__((noreturn));

#endif
