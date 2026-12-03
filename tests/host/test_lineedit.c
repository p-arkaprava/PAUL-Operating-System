/* tests/host/test_lineedit.c - line editing, history and completion on
 * Linux (Day 30). lib/lineedit.c uses our libk string functions; here
 * glibc provides them under the same names. */
#include <stdio.h>
#include <string.h>
#include "lineedit.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

static void type(struct lineedit *le, const char *s)
{
    while (*s)
        le_insert(le, *s++);
}

static const char *const words[] = { "help", "heap", "history", "halt", "uptime", NULL };
static const char *source(unsigned i, void *ctx)
{
    (void)ctx;
    return i < 5 ? words[i] : NULL;
}

/* Returns every candidate in the SAME static buffer. */
static const char *reusing_source(unsigned i, void *ctx)
{
    static const char *const all[] = { "docs/", "tmp/", "readme.txt", NULL };
    static char shared[16];
    (void)ctx;
    if (!all[i])
        return NULL;
    strcpy(shared, all[i]);
    return shared;
}

int main(void)
{
    char buf[16];
    struct lineedit le;

    /* ---- editing ------------------------------------------------------- */
    le_init(&le, buf, sizeof buf);
    CHECK(le.len == 0 && le.pos == 0 && buf[0] == '\0');
    type(&le, "helo");
    CHECK(strcmp(buf, "helo") == 0 && le.pos == 4);
    le_move(&le, -1);                          /* cursor before 'o'        */
    le_insert(&le, 'l');
    CHECK(strcmp(buf, "hello") == 0 && le.pos == 4 && le.len == 5);
    le_home(&le);
    le_insert(&le, '>');
    CHECK(strcmp(buf, ">hello") == 0 && le.pos == 1);
    CHECK(le_backspace(&le) && strcmp(buf, "hello") == 0 && le.pos == 0);
    CHECK(!le_backspace(&le));                 /* nothing left of the cursor */
    CHECK(le_delete(&le) && strcmp(buf, "ello") == 0);
    le_end(&le);
    CHECK(!le_delete(&le) && le.pos == 4);     /* nothing under the cursor  */
    le_move(&le, -100);
    CHECK(le.pos == 0);
    le_move(&le, 100);
    CHECK(le.pos == 4);

    /* full: 15 characters + '\0' */
    le_set(&le, "");
    for (int i = 0; i < 20; i++)
        le_insert(&le, 'x');
    CHECK(le.len == 15 && buf[15] == '\0');
    le_set(&le, "a very long line indeed");    /* truncated, terminated    */
    CHECK(le.len == 15 && strlen(buf) == 15 && le.pos == 15);

    /* kills */
    le_set(&le, "echo hi there");
    le_kill_word(&le);
    CHECK(strcmp(buf, "echo hi ") == 0 && le.pos == 8);
    le_kill_word(&le);                         /* trailing space + "hi"    */
    CHECK(strcmp(buf, "echo ") == 0);
    le_set(&le, "abcdef");
    le_move(&le, -3);
    le_kill_to_end(&le);
    CHECK(strcmp(buf, "abc") == 0 && le.len == 3);
    le_kill_line(&le);
    CHECK(le.len == 0 && buf[0] == '\0');
    le_set(&le, "cat  notes");
    le_move(&le, -5);                          /* cursor after "cat  "      */
    CHECK(le_word_start(&le) == 0);

    /* ---- history ------------------------------------------------------ */
    static struct history h;
    CHECK(hist_size(&h) == 0 && hist_back(&h, 0) == NULL);
    hist_add(&h, "help");
    hist_add(&h, "   ");                       /* blank: ignored           */
    hist_add(&h, "uptime");
    hist_add(&h, "uptime");                    /* duplicate of newest      */
    CHECK(hist_size(&h) == 2);
    CHECK(strcmp(hist_back(&h, 0), "uptime") == 0);
    CHECK(strcmp(hist_back(&h, 1), "help") == 0 && hist_back(&h, 2) == NULL);
    CHECK(strcmp(hist_number(&h, 1), "help") == 0 && hist_number(&h, 3) == NULL);
    char line[16];
    for (int i = 0; i < HIST_MAX + 5; i++) {   /* wrap the ring            */
        snprintf(line, sizeof line, "cmd %d", i);
        hist_add(&h, line);
    }
    CHECK(hist_size(&h) == HIST_MAX);
    CHECK(h.added == 2 + HIST_MAX + 5);
    CHECK(hist_first_number(&h) == h.added - HIST_MAX + 1);
    CHECK(strcmp(hist_back(&h, 0), "cmd 36") == 0);
    CHECK(hist_number(&h, 1) == NULL);         /* fell off the ring        */
    CHECK(strcmp(hist_number(&h, h.added), "cmd 36") == 0);

    /* ---- completion --------------------------------------------------- */
    struct completion c;
    complete("up", 2, source, NULL, &c);
    CHECK(c.matches == 1 && c.common == 6 && strcmp(c.first, "uptime") == 0);
    complete("he", 2, source, NULL, &c);       /* help, heap: "he" + nothing */
    CHECK(c.matches == 2 && c.common == 2);
    complete("hi", 2, source, NULL, &c);
    CHECK(c.matches == 1 && c.common == 7);
    complete("h", 1, source, NULL, &c);        /* help heap history halt   */
    CHECK(c.matches == 4 && c.common == 1);
    complete("hel", 3, source, NULL, &c);
    CHECK(c.matches == 1 && c.common == 4);
    complete("x", 1, source, NULL, &c);
    CHECK(c.matches == 0 && c.first[0] == '\0');
    complete("", 0, source, NULL, &c);         /* everything               */
    CHECK(c.matches == 5 && c.common == 0);

    /* a source that reuses ONE buffer (like the file-name source does):
     * the first match must survive the later candidates overwriting it */
    complete("tm", 2, reusing_source, NULL, &c);
    CHECK(c.matches == 1 && strcmp(c.first, "tmp/") == 0 && c.common == 4);

    printf("lineedit: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
