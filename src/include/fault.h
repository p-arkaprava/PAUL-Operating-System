/* src/include/fault.h - catch a CPU exception instead of dying from it.
 *
 * Usage (the two statements must be in the SAME function):
 *
 *     struct fault_catcher fc;
 *     fault_arm(&fc);
 *     if (ksetjmp(&fc.jb) == 0) {
 *         risky();              // if this faults, we jump to 'else'
 *         fault_disarm();       // no fault: switch the catcher off
 *     } else {
 *         // fc.vector, fc.err_code, fc.eip, fc.cr2 describe the fault
 *     }
 *
 * Linux has the same idea in a much bigger form ("exception tables"):
 * copy_from_user() may touch a bad user pointer, and the page-fault
 * handler jumps to a fix-up address instead of crashing the kernel.
 */
#ifndef PAULOS_FAULT_H
#define PAULOS_FAULT_H

#include <stdint.h>
#include "setjmp.h"

struct fault_catcher {
    struct kjmp_buf jb;
    uint32_t vector;       /* which exception happened                 */
    uint32_t err_code;     /* its error code (0 if it has none)        */
    uint32_t eip;          /* the faulting instruction                 */
    uint32_t cr2;          /* faulting address (page faults only)      */
};

void fault_arm(struct fault_catcher *fc);
void fault_disarm(void);

#endif
