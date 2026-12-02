/* src/kernel/readline.c - read one line of text, with basic editing.
 *
 *   Backspace   erase the last character
 *   Ctrl-U      erase the whole line
 *   Ctrl-L      clear the screen, keep the line
 *   Ctrl-C      abandon the line (returns -1)
 *   Enter       finish (the '\n' is NOT stored)
 *
 * This is "cooked" (canonical) input, like a Unix terminal: the program
 * only sees finished lines, and the editing happens below it. In Unix the
 * TTY layer in the kernel does exactly this job (Ch 12.3 of the book).
 */
#include <stddef.h>
#include "console.h"
#include "input.h"
#include "readline.h"
#include "vga.h"

#define CTRL(c) ((c) & 0x1F)

int kreadline(const char *prompt, char *buf, size_t size)
{
    size_t len = 0;

    kputs(prompt);
    for (;;) {
        int c = input_getc();

        if (c == '\n' || c == '\r') {
            kputc('\n');
            buf[len] = '\0';
            return (int)len;
        }
        if (c == '\b' || c == 0x7F) {          /* 0x7F: DEL from a terminal */
            if (len > 0) {
                len--;
                kputs("\b \b");                /* serial terminals need the */
            }                                  /* space to really erase     */
            continue;
        }
        if (c == CTRL('U')) {
            while (len > 0) {
                len--;
                kputs("\b \b");
            }
            continue;
        }
        if (c == CTRL('C')) {
            kputs("^C\n");
            buf[0] = '\0';
            return -1;
        }
        if (c == CTRL('L')) {
            vga_clear();
            kputs(prompt);
            for (size_t i = 0; i < len; i++)
                kputc(buf[i]);
            continue;
        }
        if (c == '\t')
            c = ' ';
        if (c < ' ' || c > '~')                /* other control bytes and   */
            continue;                          /* special keys: ignore      */
        if (len + 1 < size) {                  /* keep room for the '\0'    */
            buf[len++] = (char)c;
            kputc((char)c);
        }
    }
}
