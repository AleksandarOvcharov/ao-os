/* keyb: the letters of the keyboard. */
#include "commands_internal.h"
#include "keyboard.h"

void cmd_keyb(const char* args) {
    if (strcmp(args, "bg") == 0 || strcmp(args, "en") == 0) keyboard_set_bulgarian(args[0] == 'b');
    else if (*args) {
        terminal_writestring("Usage: keyb [en|bg]\n");
        return;
    }
    terminal_writestring(keyboard_bulgarian() ? "Keyboard: Bulgarian (phonetic)" : "Keyboard: English");
    terminal_writestring(", Alt+Shift changes it\n");
}
