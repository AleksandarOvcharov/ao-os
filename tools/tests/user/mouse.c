/* Prints what the mouse does, one line per event: "mouse: <what> col row buttons".
 * Quits on 'q'. Built like the other tests (see crash.c); run it in graphics mode. */
#include "ao.h"

static void number(int v) {
    char s[12];
    ao_itoa(v, s);
    ao_print(" ");
    ao_print(s);
}

void _start(void) {
    ao_println("mouse: ready");
    for (;;) {
        if (ao_getkey() == 'q') break;
        ao_mouse_event_t e;
        if (ao_mouse_event(&e) != 1) { ao_sleep_ticks(1); continue; }
        ao_print("mouse:");
        ao_print(e.type == AO_MOUSE_MOVED ? " move" : e.type == AO_MOUSE_PRESSED ? " press" : " release");
        number(e.col); number(e.row); number(e.buttons); number(e.button);
        ao_println("");
    }
    ao_println("mouse: bye");
    ao_exit(0);
}
