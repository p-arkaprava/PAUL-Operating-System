/* src/include/input.h - the kernel's input queue (keyboard + serial).
 *
 * Bytes 0x01-0x7F are ASCII characters. Bytes 0x80-0xFF are keycodes of
 * special keys (KEY_UP, KEY_DELETE, ... from keymap.h) so line editing
 * can react to arrows later. */
#ifndef PAULOS_INPUT_H
#define PAULOS_INPUT_H

#include <stdint.h>

void     input_push(uint8_t byte);   /* from interrupt handlers          */
int      input_getc(void);           /* wait for the next byte           */
int      input_trygetc(void);        /* next byte, or -1 if none         */
uint32_t input_pending(void);        /* bytes waiting                    */
uint32_t input_dropped(void);        /* bytes lost because it was full   */

#endif
