/* PS/2 scancode tables and translation logic */
#include "keyboard.h"
#include "scancode.h"
#include "cp1251.h"

static const char scancode_to_ascii[] = {
    0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' '
};

static const char scancode_to_ascii_shift[] = {
    0, 27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0, ' '
};

static int shift_pressed = 0;
static int ctrl_pressed = 0;
static int alt_pressed = 0;
static int extended_key = 0;
static int win_pressed, win_used;               /* used: another key went down meanwhile */

static volatile int bulgarian;                  /* the letters are those of the Bulgarian phonetic keyboard */
static int switching;                           /* Alt and Shift are down, and nothing else was pressed */

int keyboard_bulgarian(void) { return bulgarian; }
void keyboard_set_bulgarian(int on) { bulgarian = on; }

static unsigned char to_bulgarian(unsigned char ch) {
    const char* keys = shift_pressed ? CP1251_KEYS_SHIFT : CP1251_KEYS;
    for (int i = 0; keys[i]; i++) if (keys[i] == ch) return (unsigned char)((shift_pressed ? 0xC0 : 0xE0) + i);
    return ch;
}

/* When Alt or Shift comes up after both were down. */
static void maybe_switch(void) {
    if (switching) bulgarian = !bulgarian;
    switching = 0;
}

unsigned char translate_scancode(unsigned char scancode) {
    if (scancode == 0xE0) {
        extended_key = 1;
        return 0;
    }

    /* Keyboards put a Shift that nobody pressed or let go around the arrows. */
    if (extended_key && ((scancode & 0x7F) == 0x2A || (scancode & 0x7F) == 0x36)) {
        extended_key = 0;
        return 0;
    }

    if (scancode == 0x2A || scancode == 0x36) {
        shift_pressed = 1;
        switching = alt_pressed;
        return 0;
    }
    if (scancode == 0xAA || scancode == 0xB6) {
        shift_pressed = 0;
        maybe_switch();
        return 0;
    }

    /* Ctrl and Alt, both sides: the right ones come after 0xE0 */
    if ((scancode & 0x7F) == 0x1D) {
        ctrl_pressed = !(scancode & 0x80);
        extended_key = 0;
        return 0;
    }
    if ((scancode & 0x7F) == 0x38) {
        alt_pressed = !(scancode & 0x80);
        if (alt_pressed) switching = shift_pressed;
        else maybe_switch();
        extended_key = 0;
        return 0;
    }

    if (extended_key && ((scancode & 0x7F) == 0x5B || (scancode & 0x7F) == 0x5C)) {
        extended_key = 0;
        if (scancode & 0x80) {
            win_pressed = 0;
            return win_used ? 0 : KEY_WIN;
        }
        if (!win_pressed) win_used = 0;         /* a held key repeats */
        win_pressed = 1;
        return 0;
    }

    if (scancode & 0x80) {
        extended_key = 0;
        return 0;
    }
    switching = 0;

    if (win_pressed) {                          /* nothing is typed with it */
        win_used = 1;
        extended_key = 0;
        return scancode == 0x20 ? KEY_WIN_D : scancode == 0x26 ? KEY_WIN_L : 0;
    }

    if (alt_pressed && scancode == 0x0F) return KEY_ALT_TAB;
    if (alt_pressed && scancode == 0x3E) return KEY_ALT_F4;
    if (ctrl_pressed && scancode == 0x01) return KEY_CTRL_ESC;

    if (extended_key) {
        extended_key = 0;
        int shift = shift_pressed ? KEY_SHIFT : 0;
        switch (scancode) {
            case 0x48: return KEY_UP + shift;
            case 0x50: return KEY_DOWN + shift;
            case 0x4B: return KEY_LEFT + shift;
            case 0x4D: return KEY_RIGHT + shift;
            case 0x49: return KEY_PAGEUP + shift;
            case 0x51: return KEY_PAGEDOWN + shift;
            case 0x47: return KEY_HOME + shift;
            case 0x4F: return KEY_END + shift;
            case 0x53: return KEY_DELETE + shift;
            case 0x37: return KEY_PRINT;
            default: return 0;
        }
    }

    if (scancode < sizeof(scancode_to_ascii)) {
        char ch;
        if (shift_pressed) {
            ch = scancode_to_ascii_shift[scancode];
        } else {
            ch = scancode_to_ascii[scancode];
        }

        if (ctrl_pressed && ch >= 'a' && ch <= 'z') {
            return ch - 'a' + 1;
        }
        if (ctrl_pressed && ch >= 'A' && ch <= 'Z') {
            return ch - 'A' + 1;
        }

        return bulgarian ? to_bulgarian((unsigned char)ch) : (unsigned char)ch;
    }

    return 0;
}
