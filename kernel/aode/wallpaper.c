/* The wallpaper: the color from the settings, lighter at the top and darker at
 * the bottom, with three wide soft waves. */
#include "aode_internal.h"

#define FINE 16                 /* steps between one shade and the next */

static int screen_w, screen_h;

void wallpaper_init(int width, int height) {
    screen_w = width;
    screen_h = height;
}

/* A sine of about -256..256 made of parabolas; a turn is 1024. */
static int wave(int angle) {
    int a = angle & 511, v = a * (512 - a) / 256;
    return angle & 512 ? -v : v;
}

/* Lighter (up to 255 * FINE) or darker (below 0) than the color itself. */
static uint32_t shade(uint32_t color, int light) {
    light >>= 4;                /* FINE; rounds down below 0 too */
    return light < 0 ? mix_color(color, 0x000000, -light) : mix_color(color, 0xFFFFFF, light);
}

void wallpaper_draw(canvas_t* c) {
    /* where each wave begins, how high it is, how long and where it starts */
    static const struct { int top, height, turns, start; } waves[] = { { 40, 9, 620, 150 }, { 57, 10, 760, 560 }, { 76, 8, 560, 900 } };
    /* a pattern hides the steps between shades */
    static const uint8_t pattern[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    /* no division for each pixel: how much light goes away per row, and per 1/16 of a row in a wave */
    int reach = screen_h * 45 / 100 * 16, fall = (116 * FINE << 12) / screen_h, fade = (30 * FINE << 12) / reach;
    for (int i = 0; i < c->w; i++) {
        int x = c->x + i, top[3];                       /* in 1/16 of a row, so that the edges are smooth */
        for (int k = 0; k < 3; k++)
            top[k] = screen_h * waves[k].top * 16 / 100 + screen_h * waves[k].height / 100 * wave(waves[k].start + x * waves[k].turns / screen_w) / 16;
        for (int j = 0; j < c->h; j++) {
            int y = c->y + j, light = 56 * FINE - (y * fall >> 12);
            for (int k = 0; k < 3; k++) {               /* brightest at its edge, gone further down */
                int deep = y * 16 - top[k];
                if (deep <= 0 || deep >= reach) continue;
                int more = (reach - deep) * fade >> 12;
                light += deep < 32 ? more * deep / 32 : more;
            }
            light += pattern[y & 3][x & 3];
            c->pixels[j * c->w + i] = shade(aode_config.color, light);
        }
    }
}
