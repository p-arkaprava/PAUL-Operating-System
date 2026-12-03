/* src/include/readline.h - line input with editing (Days 20, 30). */
#ifndef PAULOS_READLINE_H
#define PAULOS_READLINE_H

#include <stddef.h>
#include "lineedit.h"

/* Optional extras for kreadline_ex. Any field may be NULL. */
struct rl_config {
    struct history *hist;           /* Up/Down browse it, Enter adds to it */
    complete_source first_word;     /* Tab on the first word (commands)    */
    complete_source other_words;    /* Tab on later words (file names)     */
    void           *ctx;            /* passed to the sources               */
    /* Called before other_words with the part of the word up to its last
     * '/' ("docs/" for "docs/ke"), so the source can list that directory. */
    void          (*set_dir)(const char *dir, size_t len, void *ctx);
};

/* Print prompt, read a line into buf (always '\0'-terminated).
 * Returns the length, or -1 if the user pressed Ctrl-C. */
int kreadline(const char *prompt, char *buf, size_t size);

/* Wait for one key: ASCII, or a KEY_* code (>= 0x80) for arrows etc.,
 * from the PS/2 keyboard or a VT100 escape sequence from serial. */
int read_key(void);
int kreadline_ex(const char *prompt, char *buf, size_t size,
                 const struct rl_config *cfg);

#endif
