/* The keyboard's language: English, or Bulgarian with each letter on the Latin one that sounds like it */
#include "aode_internal.h"

/* Letters as in letters.h, that is windows-1251; the capitals are 32 below. */
static const char latin[] =    "qwertyuiop[]asdfghjkl`\\zxcvbnm";
static const char cyrillic[] = "\xFF\xE2\xE5\xF0\xF2\xFA\xF3\xE8\xEE\xEF\xF8\xF9\xE0\xF1\xE4\xF4\xE3\xF5\xE9\xEA\xEB\xF7\xFE\xE7\xFC\xF6\xE6\xE1\xED\xEC";
static const char latin_shift[] = "QWERTYUIOP{}ASDFGHJKL~|ZXCVBNM";

static int bulgarian;

void layout_init(void) { bulgarian = 0; }
void layout_switch(void) { bulgarian = !bulgarian; }
int layout_bulgarian(void) { return bulgarian; }

uint8_t layout_key(uint8_t key) {
    if (!bulgarian || key <= ' ' || key >= 127) return key;
    for (int i = 0; latin[i]; i++) {
        if (latin[i] == key) return (uint8_t)cyrillic[i];
        if (latin_shift[i] == key) return (uint8_t)(cyrillic[i] - 32);
    }
    return key;
}

char layout_latin(char letter) {
    for (int i = 0; latin[i]; i++) if (letter == cyrillic[i] || letter == (char)(cyrillic[i] - 32)) return latin[i];
    return letter;
}
