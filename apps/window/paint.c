/* paint.aob: draw with the mouse. Left button paints, a click on the palette
 * picks a color, C clears, Q or Esc quits. */
#include "ao.h"

#define BAR 32

static const uint32_t colors[] = {
    0xFFFFFF, 0xFF5555, 0xFFAA00, 0xFFFF55, 0x55FF55, 0x55FFFF, 0x5555FF, 0xFF55FF, 0x000000,
};
#define NCOLORS (int)(sizeof colors / sizeof colors[0])

static ao_screen_t scr;

static void draw_bar(int chosen) {
    ao_fill_rect(0, 0, scr.width, BAR, 0x303030);
    for (int i = 0; i < NCOLORS; i++) {
        int x = 8 + i * 40;
        ao_fill_rect(x - 2, 2, 36, 28, i == chosen ? 0xFFFFFF : 0x303030);
        ao_fill_rect(x, 4, 32, 24, colors[i]);
    }
    ao_draw_text(8 + NCOLORS * 40 + 8, 8, "left: paint   C: clear   Q: quit", 0xFFFFFF, 0x303030);
}

static void clear(void) {
    ao_fill_rect(0, BAR, scr.width, scr.height - BAR, 0x101820);
}

AO_NEEDS(0);

void _start(void) {
    if (ao_screen(&scr) != 0) {
        ao_println("paint needs a graphics mode");
        ao_exit(1);
    }
    int chosen = 0;
    draw_bar(chosen);
    clear();

    int held = 0;                           /* the left button is down */
    for (;;) {
        int key = ao_getkey();
        if (cp1251_latin(key) == 'q' || key == 27) break;
        if (cp1251_latin(key) == 'c') clear();

        ao_mouse_event_t e;
        if (ao_mouse_event(&e) != 1) { ao_sleep_ticks(1); continue; }
        if (e.type == AO_MOUSE_PRESSED && e.button == AO_MOUSE_LEFT) held = 1;
        if (e.type == AO_MOUSE_RELEASED && e.button == AO_MOUSE_LEFT) held = 0;
        if (!held) continue;

        if (e.y < BAR) {
            int i = (e.x - 8) / 40;
            if (e.x >= 8 && i < NCOLORS && i != chosen) draw_bar(chosen = i);
        } else {
            ao_fill_rect(e.x - 2, e.y - 2, 5, 5, colors[chosen]);
        }
    }
    ao_exit(0);
}
