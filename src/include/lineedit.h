/* src/include/lineedit.h - the logic of line editing, history and Tab
 * completion (Day 30).
 *
 * Pure data manipulation: no screen, no keyboard. readline.c turns keys
 * into calls here and then redraws; tests/host/test_lineedit.c checks
 * every operation on Linux. Keeping LOGIC apart from I/O is what makes
 * kernel code testable. */
#ifndef PAULOS_LINEEDIT_H
#define PAULOS_LINEEDIT_H

#include <stddef.h>

/* ---- one line being edited -------------------------------------------- */
struct lineedit {
    char  *buf;              /* always '\0'-terminated                 */
    size_t cap;              /* size of buf, including the '\0'        */
    size_t len;              /* characters in the line                 */
    size_t pos;              /* cursor: 0..len (insert happens here)   */
};

void   le_init(struct lineedit *le, char *buf, size_t cap);
int    le_insert(struct lineedit *le, char c);   /* 0 if the line is full */
int    le_backspace(struct lineedit *le);        /* delete left of cursor */
int    le_delete(struct lineedit *le);           /* delete under cursor   */
void   le_move(struct lineedit *le, long delta); /* clamped               */
void   le_home(struct lineedit *le);
void   le_end(struct lineedit *le);
void   le_kill_to_end(struct lineedit *le);      /* Ctrl-K                */
void   le_kill_line(struct lineedit *le);        /* Ctrl-U                */
void   le_kill_word(struct lineedit *le);        /* Ctrl-W                */
void   le_set(struct lineedit *le, const char *s);  /* replace, cursor at end */
size_t le_word_start(const struct lineedit *le); /* start of the word left of the cursor */

/* ---- history ----------------------------------------------------------- */
#define HIST_MAX 32
#define HIST_LEN 128

struct history {
    char     lines[HIST_MAX][HIST_LEN];
    unsigned added;          /* lines ever added; line n is number n (1-based) */
};

void        hist_add(struct history *h, const char *line);
unsigned    hist_size(const struct history *h);         /* lines still kept */
const char *hist_back(const struct history *h, unsigned back); /* 0 = newest */
const char *hist_number(const struct history *h, unsigned n);  /* like !n   */
unsigned    hist_first_number(const struct history *h);

/* ---- Tab completion ----------------------------------------------------- */
/* A source of candidates: return the i-th one, or NULL after the last. */
typedef const char *(*complete_source)(unsigned i, void *ctx);

#define COMPLETE_MAX 64

/* A source may reuse one static buffer for every candidate it returns,
 * so complete() COPIES the first match instead of keeping the pointer. */
struct completion {
    unsigned matches;            /* how many candidates start with the prefix */
    size_t   common;             /* length of their longest common prefix     */
    char     first[COMPLETE_MAX];/* the first match (the common part is here) */
};

void complete(const char *prefix, size_t plen, complete_source src, void *ctx,
              struct completion *out);

#endif
