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

/* Squares from the last place to this one: a fast mouse gives only a few places. */
static void line(int x0, int y0, int x, int y, uint32_t color) {
    int dx = x - x0, dy = y - y0;
    int far = dx < 0 ? -dx : dx, down = dy < 0 ? -dy : dy, steps = far > down ? far : down;
    for (int i = 0; i <= steps; i += 2) {
        int py = steps ? y0 + dy * i / steps : y0;
        if (py >= BAR + 2) ao_fill_rect((steps ? x0 + dx * i / steps : x0) - 2, py - 2, 5, 5, color);
    }
}

static void clear(void) {
    ao_fill_rect(0, BAR, scr.width, scr.height - BAR, 0x101820);
}

void _start(void) {
    if (ao_screen(&scr) != 0) {
        ao_println("paint needs a graphics mode");
        ao_exit(1);
    }
    int chosen = 0;
    draw_bar(chosen);
    clear();

    int held = 0, lastx = 0, lasty = 0;     /* the left button is down, and where it was */
    for (;;) {
        int key = ao_getkey();
        if (key == 'q' || key == 'Q' || key == 27) break;
        if (key == 'c' || key == 'C') clear();

        ao_mouse_event_t e;
        if (ao_mouse_event(&e) != 1) { ao_sleep_ticks(1); continue; }
        if (e.type == AO_MOUSE_PRESSED && e.button == AO_MOUSE_LEFT) { held = 1; lastx = e.x; lasty = e.y; }
        if (e.type == AO_MOUSE_RELEASED && e.button == AO_MOUSE_LEFT) held = 0;
        if (!held) continue;

        if (e.y < BAR) {
            int i = (e.x - 8) / 40;
            if (e.x >= 8 && i < NCOLORS && i != chosen) draw_bar(chosen = i);
        } else {
            line(lastx, lasty, e.x, e.y, colors[chosen]);
        }
        lastx = e.x;
        lasty = e.y;
    }
    ao_exit(0);
}
