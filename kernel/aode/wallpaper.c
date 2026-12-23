/* The wallpaper: a dark sky with a glow and four waves in front of it, each with
 * a shadow on what is behind. The first wave has the color from the settings, the
 * others go over to a second color, which is the first with its red, green and
 * blue changed around (blue gives pink). */
#include "aode_internal.h"

#define WAVES 4
#define SKY (-1)

typedef struct { int c[3]; } fine_t;    /* red, green, blue in 1/256 */

static int screen_w, screen_h;

void wallpaper_init(int width, int height) {
    screen_w = width;
    screen_h = height;
}

/* part of 4096: how much of b */
static fine_t mix(fine_t a, fine_t b, int part) {
    for (int i = 0; i < 3; i++) a.c[i] += (b.c[i] - a.c[i]) * part / 4096;
    return a;
}

/* A sine of -4096..4096 made of parabolas; a turn is 65536. */
static int sine(int angle) {
    int a = angle & 32767, v = a * (32768 - a) >> 16;
    v -= (v - v * v / 4096) * 58 / 256;
    return angle & 32768 ? -v : v;
}

/* What does not change from pixel to pixel */
static struct {
    fine_t sky, sky_low, glow;
    fine_t left[WAVES], right[WAVES], low[WAVES];       /* a wave's edge at both sides of the screen, and deep inside */
} paint;

static void mix_paint(void) {
    static const fine_t black, white = { { 65280, 65280, 65280 } };
    uint32_t rgb = aode_config.color;
    int r = (rgb >> 16 & 255) << 8, g = (int)(rgb & 0xFF00), b = (rgb & 255) << 8;
    fine_t first = { { r, g, b } }, second = { { b, r, g } };
    paint.sky = mix(first, black, 2950);
    paint.sky_low = mix(mix(first, second, 1430), black, 2250);
    paint.glow = mix(first, white, 490);
    for (int k = 0; k < WAVES; k++) {
        int part = 4096 * k / (WAVES - 1), more = part + 1230 > 4096 ? 4096 : part + 1230;
        paint.left[k] = mix(mix(first, second, part), white, 900 - 160 * k);
        paint.right[k] = mix(mix(first, second, more), white, 410);
        paint.low[k] = mix(mix(first, second, part * 6 / 10), black, 1840 + part / 10);
    }
}

typedef struct {
    int x;
    int edge[WAVES];            /* where the waves begin, in 1/16 of a row */
    fine_t top[WAVES];          /* their colors there */
} column_t;

static void column(column_t* o, int x) {
    /* in 1/100 of the screen's height; turns and start in 1/65536 of a turn */
    static const struct { int top, height, slope, turns, start; } waves[WAVES] = {
        { 50, 12, -30, 40600, 3300 }, { 66, 11, -22, 45900, 27500 }, { 82, 10, -12, 43300, 52400 }, { 100, 9, 5, 52400, 9800 } };
    int across = x * 4096 / screen_w;
    o->x = x;
    for (int k = 0; k < WAVES; k++) {
        o->edge[k] = screen_h * 16 * waves[k].top / 100 + screen_h * waves[k].slope / 100 * (across - 2048) / 256
                   + screen_h * waves[k].height / 100 * sine(waves[k].start + across * waves[k].turns / 4096) / 256;
        o->top[k] = mix(paint.left[k], paint.right[k], across);
    }
}

static fine_t sky(int x, int y) {
    fine_t c = mix(paint.sky, paint.sky_low, y * 13 / 10 >= screen_h ? 4096 : y * 5325 / screen_h);
    int dx = (x * 1024 / screen_w - 768) * 4 / 3, dy = (y * 1024 / screen_h - 123) * 16 / 15;
    int far = (dx * dx + dy * dy) / 256;                /* 4096: where the glow ends */
    return far >= 4096 ? c : mix(c, paint.glow, (4096 - far) * (4096 - far) / 8192);
}

/* The color of wave k (or the sky) here, with the shadows of the waves before it. */
static fine_t color_of(const column_t* o, int k, int y) {
    fine_t c;
    if (k == SKY) c = sky(o->x, y);
    else {
        int deep = (y * 16 - o->edge[k]) * 100 / 42 * 256 / screen_h;
        c = mix(o->top[k], paint.low[k], deep < 0 ? 0 : deep > 4096 ? 4096 : deep);
    }
    for (int j = k + 1; j < WAVES; j++) {
        int far = (o->edge[j] - y * 16) * 40 / screen_h;        /* 64: a tenth of the screen */
        if (far >= 64) continue;
        int dark = far < 0 ? 64 : 64 - far;
        for (int i = 0; i < 3; i++) c.c[i] -= c.c[i] * dark / 64 * dark / 200;
    }
    return c;
}

void wallpaper_draw(canvas_t* c) {
    /* a pattern hides the steps between shades */
    static const uint8_t pattern[4][4] = { { 0, 128, 32, 160 }, { 192, 64, 224, 96 }, { 48, 176, 16, 144 }, { 240, 112, 208, 80 } };
    mix_paint();
    for (int i = 0; i < c->w; i++) {
        column_t o;
        column(&o, c->x + i);
        for (int j = 0; j < c->h; j++) {
            int y = c->y + j, k = WAVES - 1;
            while (k > SKY && y * 16 <= o.edge[k]) k--;
            fine_t f = color_of(&o, k, y);
            if (k > SKY && y * 16 - o.edge[k] < 24)     /* a smooth edge */
                f = mix(color_of(&o, k - 1, y), f, (y * 16 - o.edge[k]) * 4096 / 24);
            uint32_t rgb = 0;
            for (int n = 0; n < 3; n++) {
                int v = (f.c[n] + pattern[y & 3][(c->x + i) & 3]) >> 8;
                rgb = rgb << 8 | (uint32_t)(v > 255 ? 255 : v);
            }
            c->pixels[j * c->w + i] = rgb;
        }
    }
}
