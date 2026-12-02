/* src/drivers/keymap.c - scancode set 1 decoder, US QWERTY layout.
 *
 * A PS/2 keyboard does not send characters. It sends SCANCODES: numbers
 * that say which physical key went down or came up.
 *
 *   press 'A'            1E          (MAKE code)
 *   release 'A'          9E          (BREAK code = make | 0x80)
 *   press right Ctrl     E0 1D       (extended keys: E0 prefix)
 *   press Pause          E1 1D 45 E1 9D C5   (no break code at all!)
 *
 * The keyboard itself speaks "set 2"; the 8042 controller on the
 * motherboard TRANSLATES it to the older "set 1" for compatibility with
 * the IBM PC/XT, and BIOSes leave that translation on. So we decode set 1.
 *
 * Turning a keycode into a CHARACTER is a separate step that depends on
 * the layout (US, UK, German...) and on Shift / Caps Lock / Ctrl.
 */
#include "keymap.h"

/* Characters for keycodes 0x00..0x58, without and with Shift.
 * 0 = the key types nothing (modifiers, F-keys, locks). */
static const char normal_map[0x59] = {
    0,   27,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', '\t',
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', 0,  'a', 's',
    'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0,  '\\', 'z', 'x', 'c', 'v',
    'b', 'n', 'm', ',', '.', '/', 0,   '*', 0,   ' ', 0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   '7', '8', '9', '-', '4', '5', '6', '+', '1',
    '2', '3', '0', '.', 0,   0,   0,   0,   0,
};

static const char shift_map[0x59] = {
    0,   27,  '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b', '\t',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n', 0,  'A', 'S',
    'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0,   '|', 'Z', 'X', 'C', 'V',
    'B', 'N', 'M', '<', '>', '?', 0,   '*', 0,   ' ', 0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   '7', '8', '9', '-', '4', '5', '6', '+', '1',
    '2', '3', '0', '.', 0,   0,   0,   0,   0,
};

static int is_letter(char c) { return c >= 'a' && c <= 'z'; }

/* Keypad keys 0x47..0x53 that are digits (or '.') when Num Lock is on,
 * and navigation keys (Home, Up, ...) when it is off. '-' and '+' (0x4A,
 * 0x4E) type the same either way. */
static int is_keypad_nav(uint8_t code)
{
    return code >= 0x47 && code <= 0x53 && code != 0x4A && code != 0x4E;
}

static void update_mods(struct kbd_state *st, uint8_t keycode, int pressed)
{
    uint8_t bit = 0;
    switch (keycode) {
    case KEY_LSHIFT: bit = MOD_LSHIFT; break;
    case KEY_RSHIFT: bit = MOD_RSHIFT; break;
    case KEY_LCTRL:  bit = MOD_LCTRL;  break;
    case KEY_RCTRL:  bit = MOD_RCTRL;  break;
    case KEY_LALT:   bit = MOD_LALT;   break;
    case KEY_RALT:   bit = MOD_RALT;   break;
    case KEY_CAPSLOCK:                 /* locks TOGGLE, on press only */
        if (pressed) st->mods ^= MOD_CAPS;
        return;
    case KEY_NUMLOCK:
        if (pressed) st->mods ^= MOD_NUM;
        return;
    default:
        return;
    }
    if (pressed)
        st->mods |= bit;
    else
        st->mods &= (uint8_t)~bit;
}

int kbd_decode(struct kbd_state *st, uint8_t sc, struct key_event *ev)
{
    if (st->skip) {                    /* inside a Pause sequence */
        st->skip--;
        return 0;
    }
    if (sc == 0xE1) {                  /* Pause: E1 1D 45 E1 9D C5 */
        st->skip = 5;
        return 0;
    }
    if (sc == 0xE0) {                  /* extended-key prefix */
        st->e0 = 1;
        return 0;
    }
    /* Replies to commands, not keys: 0xFA = ACK, 0xFE = resend, 0x00 and
     * 0xFF = errors. (0xAA "self-test passed" is NOT filtered: after
     * boot it means "left Shift released", and we need that.) */
    if (!st->e0 && (sc == 0x00 || sc == 0xFF || sc == 0xFA || sc == 0xFE))
        return 0;

    int     ext     = st->e0;
    int     pressed = !(sc & 0x80);
    uint8_t make    = sc & 0x7F;
    st->e0 = 0;

    /* Print Screen and friends wrap themselves in "fake shift" codes
     * (E0 2A ... E0 AA) so old software saw a shifted key. Drop them. */
    if (ext && (make == 0x2A || make == 0x36))
        return 0;

    uint8_t keycode = ext ? (uint8_t)KEY_EXT(make) : make;
    update_mods(st, keycode, pressed);

    char ascii = 0;
    if (ext) {
        if (keycode == KEY_KP_ENTER) ascii = '\n';
        if (keycode == KEY_KP_SLASH) ascii = '/';
    } else if (make < sizeof normal_map) {
        int shift = (st->mods & MOD_SHIFT) != 0;
        if (is_keypad_nav(make) && (!(st->mods & MOD_NUM) || shift)) {
            /* Num Lock off: the keypad 8 IS an Up arrow. Report the same
             * keycode as the dedicated arrow key. */
            keycode = (uint8_t)KEY_EXT(make);
        } else {
            char base = normal_map[make];
            int  upper = shift;
            if (is_letter(base) && (st->mods & MOD_CAPS))
                upper = !upper;        /* Caps Lock flips letters only */
            ascii = upper ? shift_map[make] : base;
            if ((st->mods & MOD_CTRL) && is_letter(base))
                ascii = (char)(base & 0x1F);   /* Ctrl-A = 1 ... Ctrl-Z = 26 */
        }
    }

    ev->keycode = keycode;
    ev->pressed = (uint8_t)pressed;
    ev->mods    = st->mods;
    ev->ascii   = pressed ? ascii : 0;
    return 1;
}

const char *key_name(uint8_t k)
{
    static const char *const fkeys[] = { "F1", "F2", "F3", "F4", "F5",
                                         "F6", "F7", "F8", "F9", "F10" };
    static char one[2];

    switch (k) {
    case KEY_ESC:        return "Esc";
    case KEY_BACKSPACE:  return "Backspace";
    case KEY_TAB:        return "Tab";
    case KEY_ENTER:      return "Enter";
    case KEY_LCTRL:      return "LCtrl";
    case KEY_RCTRL:      return "RCtrl";
    case KEY_LSHIFT:     return "LShift";
    case KEY_RSHIFT:     return "RShift";
    case KEY_LALT:       return "LAlt";
    case KEY_RALT:       return "RAlt (AltGr)";
    case KEY_SPACE:      return "Space";
    case KEY_CAPSLOCK:   return "CapsLock";
    case KEY_NUMLOCK:    return "NumLock";
    case KEY_SCROLLLOCK: return "ScrollLock";
    case KEY_F11:        return "F11";
    case KEY_F12:        return "F12";
    case KEY_KP_ENTER:   return "KP-Enter";
    case KEY_KP_SLASH:   return "KP-/";
    case KEY_HOME:       return "Home";
    case KEY_END:        return "End";
    case KEY_UP:         return "Up";
    case KEY_DOWN:       return "Down";
    case KEY_LEFT:       return "Left";
    case KEY_RIGHT:      return "Right";
    case KEY_PGUP:       return "PgUp";
    case KEY_PGDN:       return "PgDn";
    case KEY_INSERT:     return "Insert";
    case KEY_DELETE:     return "Delete";
    case KEY_EXT(0x5B):  return "LWin";
    case KEY_EXT(0x5C):  return "RWin";
    case KEY_EXT(0x5D):  return "Menu";
    default:
        break;
    }
    if (k >= KEY_F1 && k < KEY_F1 + 10)
        return fkeys[k - KEY_F1];
    if (k < sizeof normal_map && normal_map[k] > ' ') {
        one[0] = shift_map[k] >= 'A' && shift_map[k] <= 'Z' ? shift_map[k]
                                                             : normal_map[k];
        return one;
    }
    return "?";
}
