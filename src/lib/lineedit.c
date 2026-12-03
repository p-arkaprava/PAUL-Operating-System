/* src/lib/lineedit.c - line editing, history, completion (Day 30).
 * See lineedit.h. No hardware here: this file also builds on Linux. */
#include "lineedit.h"
#include "string.h"

/* ---- editing ------------------------------------------------------------ */
void le_init(struct lineedit *le, char *buf, size_t cap)
{
    le->buf = buf;
    le->cap = cap;
    le->len = le->pos = 0;
    buf[0] = '\0';
}

int le_insert(struct lineedit *le, char c)
{
    if (le->len + 1 >= le->cap)
        return 0;
    /* open a gap at pos: move pos..len (and the '\0') one to the right */
    memmove(le->buf + le->pos + 1, le->buf + le->pos, le->len - le->pos + 1);
    le->buf[le->pos++] = c;
    le->len++;
    return 1;
}

int le_delete(struct lineedit *le)
{
    if (le->pos == le->len)
        return 0;
    memmove(le->buf + le->pos, le->buf + le->pos + 1, le->len - le->pos);
    le->len--;
    return 1;
}

int le_backspace(struct lineedit *le)
{
    if (le->pos == 0)
        return 0;
    le->pos--;
    return le_delete(le);
}

void le_move(struct lineedit *le, long delta)
{
    long p = (long)le->pos + delta;
    if (p < 0) p = 0;
    if (p > (long)le->len) p = (long)le->len;
    le->pos = (size_t)p;
}

void le_home(struct lineedit *le) { le->pos = 0; }
void le_end(struct lineedit *le)  { le->pos = le->len; }

void le_kill_to_end(struct lineedit *le)
{
    le->len = le->pos;
    le->buf[le->len] = '\0';
}

void le_kill_line(struct lineedit *le)
{
    le->len = le->pos = 0;
    le->buf[0] = '\0';
}

size_t le_word_start(const struct lineedit *le)
{
    size_t p = le->pos;
    while (p > 0 && le->buf[p - 1] == ' ')     /* skip spaces...   */
        p--;
    while (p > 0 && le->buf[p - 1] != ' ')     /* ...then the word */
        p--;
    return p;
}

void le_kill_word(struct lineedit *le)
{
    size_t start = le_word_start(le);
    size_t n = le->pos - start;
    memmove(le->buf + start, le->buf + le->pos, le->len - le->pos + 1);
    le->len -= n;
    le->pos = start;
}

void le_set(struct lineedit *le, const char *s)
{
    size_t n = strlen(s);
    if (n >= le->cap)
        n = le->cap - 1;
    memcpy(le->buf, s, n);
    le->buf[n] = '\0';
    le->len = le->pos = n;
}

/* ---- history: a ring of the last HIST_MAX lines ------------------------- */
static int blank(const char *s)
{
    while (*s == ' ')
        s++;
    return *s == '\0';
}

void hist_add(struct history *h, const char *line)
{
    if (blank(line))
        return;
    const char *newest = hist_back(h, 0);
    if (newest && strcmp(newest, line) == 0)   /* like bash's ignoredups */
        return;
    char *slot = h->lines[h->added % HIST_MAX];
    strncpy(slot, line, HIST_LEN - 1);
    slot[HIST_LEN - 1] = '\0';
    h->added++;
}

unsigned hist_size(const struct history *h)
{
    return h->added < HIST_MAX ? h->added : HIST_MAX;
}

const char *hist_back(const struct history *h, unsigned back)
{
    if (back >= hist_size(h))
        return NULL;
    return h->lines[(h->added - 1 - back) % HIST_MAX];
}

unsigned hist_first_number(const struct history *h)
{
    return h->added - hist_size(h) + 1;
}

const char *hist_number(const struct history *h, unsigned n)
{
    if (n < hist_first_number(h) || n > h->added)
        return NULL;
    return hist_back(h, h->added - n);
}

/* ---- completion ---------------------------------------------------------- */
void complete(const char *prefix, size_t plen, complete_source src, void *ctx,
              struct completion *out)
{
    out->matches = 0;
    out->common = 0;
    out->first[0] = '\0';
    const char *c;
    for (unsigned i = 0; (c = src(i, ctx)) != NULL; i++) {
        if (strncmp(c, prefix, plen) != 0)
            continue;
        if (out->matches++ == 0) {
            strncpy(out->first, c, COMPLETE_MAX - 1);
            out->first[COMPLETE_MAX - 1] = '\0';
            out->common = strlen(out->first);
        } else {                                /* shrink to what they share */
            size_t k = plen;
            while (k < out->common && c[k] == out->first[k])
                k++;
            out->common = k;
        }
    }
}
