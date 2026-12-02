/* src/include/keyboard.h - PS/2 keyboard driver (IRQ 1). */
#ifndef PAULOS_KEYBOARD_H
#define PAULOS_KEYBOARD_H

#include <stdint.h>
#include "keymap.h"

void kbd_init(void);                 /* flush the controller, install IRQ1 */
void kbd_set_showkeys(int on);       /* 1: print every scancode (learning) */
uint32_t kbd_scancode_count(void);   /* bytes received so far              */
void kbd_reboot(void) __attribute__((noreturn));  /* pulse the CPU reset line */

#endif
