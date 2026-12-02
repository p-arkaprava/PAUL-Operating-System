/* tests/host/test_keymap.c - feed scancode bytes to the decoder.
 *
 * No keyboard needed: we play the keyboard and check every event. */
#include <stdio.h>
#include <string.h>
#include "keymap.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

static struct kbd_state st;

/* Feed a byte sequence; collect the ASCII of every key PRESS into out. */
static const char *type(const unsigned char *bytes, int n)
{
    static char out[64];
    int len = 0;
    struct key_event ev;
    for (int i = 0; i < n; i++)
        if (kbd_decode(&st, bytes[i], &ev) && ev.pressed && ev.ascii)
            out[len++] = ev.ascii;
    out[len] = 0;
    return out;
}
#define TYPE(...) type((const unsigned char[]){ __VA_ARGS__ },          \
                       sizeof((const unsigned char[]){ __VA_ARGS__ }))

int main(void)
{
    struct key_event ev;

    /* make / break of a plain key */
    CHECK(kbd_decode(&st, 0x1E, &ev) == 1);
    CHECK(ev.keycode == 0x1E && ev.pressed == 1 && ev.ascii == 'a');
    CHECK(kbd_decode(&st, 0x9E, &ev) == 1);
    CHECK(ev.keycode == 0x1E && ev.pressed == 0 && ev.ascii == 0);

    /* a word, numbers, punctuation */
    CHECK(strcmp(TYPE(0x19, 0x99, 0x1E, 0x9E, 0x16, 0x96, 0x26, 0xA6), "paul") == 0);
    CHECK(strcmp(TYPE(0x02, 0x82, 0x0B, 0x8B, 0x0C, 0x8C, 0x39, 0xB9), "10- ") == 0);
    CHECK(strcmp(TYPE(0x1C, 0x9C, 0x0E, 0x8E, 0x0F, 0x8F), "\n\b\t") == 0);

    /* Shift: held while typing, released afterwards */
    CHECK(strcmp(TYPE(0x2A, 0x23, 0xA3, 0x02, 0x82, 0xAA, 0x23, 0xA3), "H!h") == 0);
    CHECK(st.mods == 0);
    CHECK(strcmp(TYPE(0x36, 0x27, 0xA7, 0x28, 0xA8, 0xB6), ":\"") == 0); /* right shift */

    /* Caps Lock toggles on PRESS, affects letters only */
    CHECK(strcmp(TYPE(0x3A, 0xBA, 0x1E, 0x9E, 0x02, 0x82), "A1") == 0);
    CHECK(st.mods & MOD_CAPS);
    CHECK(strcmp(TYPE(0x2A, 0x1E, 0x9E, 0xAA), "a") == 0);       /* shift+caps */
    CHECK(strcmp(TYPE(0x3A, 0xBA, 0x1E, 0x9E), "a") == 0);       /* caps off   */
    CHECK(!(st.mods & MOD_CAPS));

    /* Ctrl + letter = control character */
    CHECK(strcmp(TYPE(0x1D, 0x2E, 0xAE, 0x9D), "\x03") == 0);   /* Ctrl-C */
    CHECK(st.mods == 0);

    /* extended keys: E0 prefix */
    CHECK(kbd_decode(&st, 0xE0, &ev) == 0);                     /* prefix alone */
    CHECK(kbd_decode(&st, 0x48, &ev) == 1);
    CHECK(ev.keycode == KEY_UP && ev.pressed && ev.ascii == 0);
    kbd_decode(&st, 0xE0, &ev);
    kbd_decode(&st, 0xC8, &ev);
    CHECK(ev.keycode == KEY_UP && !ev.pressed);
    kbd_decode(&st, 0xE0, &ev);
    kbd_decode(&st, 0x1D, &ev);                                  /* right Ctrl */
    CHECK(ev.keycode == KEY_RCTRL && (st.mods & MOD_RCTRL));
    CHECK(strcmp(TYPE(0x2D, 0xAD, 0xE0, 0x9D), "\x18") == 0);   /* Ctrl-X     */
    CHECK(strcmp(TYPE(0xE0, 0x1C, 0xE0, 0x9C, 0xE0, 0x35), "\n/") == 0);

    /* Print Screen's fake shifts are ignored: E0 2A E0 37 ... E0 B7 E0 AA */
    TYPE(0xE0, 0x2A, 0xE0, 0x37, 0xE0, 0xB7, 0xE0, 0xAA);
    CHECK(st.mods == 0);

    /* Pause: 6 bytes, no event, decoder in sync afterwards */
    CHECK(strcmp(TYPE(0xE1, 0x1D, 0x45, 0xE1, 0x9D, 0xC5, 0x1E, 0x9E), "a") == 0);
    CHECK(st.mods == 0);

    /* keypad: digits with Num Lock, arrows without */
    CHECK(strcmp(TYPE(0x48, 0xC8), "") == 0);                    /* num off */
    kbd_decode(&st, 0x48, &ev);
    CHECK(ev.keycode == KEY_UP);
    kbd_decode(&st, 0xC8, &ev);
    CHECK(strcmp(TYPE(0x45, 0xC5, 0x48, 0xC8, 0x53, 0xD3, 0x4E, 0xCE), "8.+") == 0);
    TYPE(0x45, 0xC5);                                            /* num off */
    CHECK(strcmp(TYPE(0x4A, 0xCA, 0x37, 0xB7), "-*") == 0);      /* always  */

    /* controller replies are not keys; 0xAA IS (left Shift up) */
    CHECK(kbd_decode(&st, 0xFA, &ev) == 0);
    CHECK(kbd_decode(&st, 0xFE, &ev) == 0);
    kbd_decode(&st, 0x2A, &ev);
    CHECK(kbd_decode(&st, 0xAA, &ev) == 1 && ev.keycode == KEY_LSHIFT && !ev.pressed);

    /* names */
    CHECK(strcmp(key_name(0x1E), "A") == 0);
    CHECK(strcmp(key_name(0x02), "1") == 0);
    CHECK(strcmp(key_name(KEY_F1 + 4), "F5") == 0);
    CHECK(strcmp(key_name(KEY_UP), "Up") == 0);
    CHECK(strcmp(key_name(KEY_ENTER), "Enter") == 0);

    printf("keymap: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
