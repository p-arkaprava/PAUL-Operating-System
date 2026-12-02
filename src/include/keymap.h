/* src/include/keymap.h - turn PS/2 scancodes into key events.
 *
 * Pure logic, no hardware: keymap.c can be unit-tested on Linux by
 * feeding it byte sequences and checking what comes out.
 *
 * KEYCODES: for an ordinary key, the keycode is its set-1 MAKE code
 * (0x1E = 'A' key). Extended keys arrive as E0 xx; their keycode is
 * 0x80 | xx, so the arrow-up key (E0 48) is keycode 0xC8.
 */
#ifndef PAULOS_KEYMAP_H
#define PAULOS_KEYMAP_H

#include <stdint.h>

/* ---- some keycodes ---------------------------------------------------- */
#define KEY_ESC        0x01
#define KEY_BACKSPACE  0x0E
#define KEY_TAB        0x0F
#define KEY_ENTER      0x1C
#define KEY_LCTRL      0x1D
#define KEY_LSHIFT     0x2A
#define KEY_RSHIFT     0x36
#define KEY_LALT       0x38
#define KEY_SPACE      0x39
#define KEY_CAPSLOCK   0x3A
#define KEY_F1         0x3B          /* F1..F10 = 0x3B..0x44 */
#define KEY_NUMLOCK    0x45
#define KEY_SCROLLLOCK 0x46
#define KEY_F11        0x57
#define KEY_F12        0x58

#define KEY_EXT(x)     (0x80 | (x))  /* an E0-prefixed key */
#define KEY_KP_ENTER   KEY_EXT(0x1C)
#define KEY_RCTRL      KEY_EXT(0x1D)
#define KEY_KP_SLASH   KEY_EXT(0x35)
#define KEY_RALT       KEY_EXT(0x38)
#define KEY_HOME       KEY_EXT(0x47)
#define KEY_UP         KEY_EXT(0x48)
#define KEY_PGUP       KEY_EXT(0x49)
#define KEY_LEFT       KEY_EXT(0x4B)
#define KEY_RIGHT      KEY_EXT(0x4D)
#define KEY_END        KEY_EXT(0x4F)
#define KEY_DOWN       KEY_EXT(0x50)
#define KEY_PGDN       KEY_EXT(0x51)
#define KEY_INSERT     KEY_EXT(0x52)
#define KEY_DELETE     KEY_EXT(0x53)

/* ---- modifier bits (struct key_event.mods / kbd_state.mods) ------------ */
#define MOD_LSHIFT 0x01
#define MOD_RSHIFT 0x02
#define MOD_LCTRL  0x04
#define MOD_RCTRL  0x08
#define MOD_LALT   0x10
#define MOD_RALT   0x20
#define MOD_CAPS   0x40              /* lock state, toggled on press */
#define MOD_NUM    0x80

#define MOD_SHIFT  (MOD_LSHIFT | MOD_RSHIFT)
#define MOD_CTRL   (MOD_LCTRL | MOD_RCTRL)
#define MOD_ALT    (MOD_LALT | MOD_RALT)

struct key_event {
    uint8_t keycode;    /* which key (see above)                         */
    uint8_t pressed;    /* 1 = make (pressed / auto-repeat), 0 = break   */
    uint8_t mods;       /* modifier state AFTER this event               */
    char    ascii;      /* character it types, or 0 (releases, F-keys..) */
};

/* Decoder state: modifiers and multi-byte sequences in progress. */
struct kbd_state {
    uint8_t mods;
    uint8_t e0;         /* 1 = previous byte was the E0 prefix           */
    uint8_t skip;       /* bytes left to ignore (Pause key: E1 ...)      */
};

/* Feed ONE byte from the keyboard. Returns 1 and fills *ev when the byte
 * completed a key event, 0 when it was only part of a sequence. */
int kbd_decode(struct kbd_state *st, uint8_t scancode, struct key_event *ev);

/* "A", "Enter", "Up", "F5", ... (for the showkeys demo). */
const char *key_name(uint8_t keycode);

#endif
