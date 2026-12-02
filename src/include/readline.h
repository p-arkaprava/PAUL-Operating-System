/* src/include/readline.h - line input with editing. */
#ifndef PAULOS_READLINE_H
#define PAULOS_READLINE_H

#include <stddef.h>

/* Print prompt, read a line into buf (always '\0'-terminated).
 * Returns the line length, or -1 if the user pressed Ctrl-C. */
int kreadline(const char *prompt, char *buf, size_t size);

#endif
