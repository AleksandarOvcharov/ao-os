/* The wallpaper: one soft blend from a warm corner to a dark one, and AO OS in
 * white letters, seen a little from the side, with light falling through them to
 * the left. The blend is made of the color from the settings and a second one,
 * which is the first with its red, green and blue changed around (blue gives pink). */
#include "../aode_internal.h"

typedef struct { int c[3]; } fine_t;    /* red, green, blue in 1/256 */

#define STOPS 4
static const int stop_at[STOPS] = { 0, 1500, 2450, 4096 };
static fine_t stop[STOPS];

static int screen_w, screen_h;
static int left, right, middle;         /* the letters: their sides, and the row between AO and OS */
static int near_h, far_h;               /* half their height at the right side, and at the left */

void wallpaper_init(int width, int height) {
    screen_w = width;
    screen_h = height;
    left = width * 71 / 100 - height * 16 / 100;
    right = left + height * 32 / 100;
    middle = (height - TASKBAR_HEIGHT) / 2;
    near_h = height * 163 / 1000;
    far_h = height * 121 / 1000;
}

/* part of 4096: how much of b */
static fine_t mix(fine_t a, fine_t b, int part) {
    for (int i = 0; i < 3; i++) a.c[i] += (b.c[i] - a.c[i]) * part / 4096;
    return a;
}

static void mix_stops(void) {
    static const fine_t black, white = { { 65280, 65280, 65280 } }, warm = { { 65280, 56320, 40960 } };
    uint32_t rgb = aode_config.color;
    int r = (rgb >> 16 & 255) << 8, g = (int)(rgb & 0xFF00), b = (rgb & 255) << 8;
    fine_t first = { { r, g, b } }, second = { { b, r, g } };
    stop[0] = mix(second, warm, 2460);
    stop[1] = mix(mix(first, second, 2050), white, 820);
    stop[2] = mix(mix(first, second, 900), black, 1100);
    stop[3] = mix(mix(first, second, 700), black, 2300);
}

static fine_t blend(int x, int y) {
    int at = (x * 4096 / screen_w + y * 4096 / screen_h) / 2, k = 0;
    while (k < STOPS - 2 && at >= stop_at[k + 1]) k++;
    return mix(stop[k], stop[k + 1], (at - stop_at[k]) * 4096 / (stop_at[k + 1] - stop_at[k]));
}

/* ── The letters ──────────────────────────────────────────────────────────
 * They lie on a plane of -1024..1024 both ways, each in its quarter: its middle
 * is 540 from the plane's, and it reaches TALL up and down. */
#define TALL  430
#define WIDE  390
#define THICK 38                        /* half a line's thickness */

static int length(int x, int y) {
    uint32_t v = (uint32_t)(x * x + y * y), root = 0;
    for (uint32_t bit = 1u << 11; bit; bit >>= 1) if ((root | bit) * (root | bit) <= v) root |= bit;
    return (int)root;
}

static int absolute(int v) { return v < 0 ? -v : v; }

/* All of these: how far this place is from the letter's line. */

/* a box of 2*wide x 2*tall with round corners */
static int far_box(int x, int y, int wide, int tall) {
    int round = tall < wide ? tall : wide;
    x = absolute(x) - (wide - round);
    y = absolute(y) - (tall - round);
    return absolute((x > 0 && y > 0 ? length(x, y) : x > y ? x : y) - round);
}

static int far_a(int x, int y) {
    x = absolute(x);
    int along = x * WIDE + (y + TALL) * 2 * TALL, all = WIDE * WIDE + 4 * TALL * TALL;
    along = along < 0 ? 0 : along > all ? all : along;
    int side = length(x - WIDE * (along / 64) / (all / 64), y + TALL - 2 * TALL * (along / 64) / (all / 64));
    int bar = x < WIDE * 2 / 3 ? absolute(y - TALL / 3) : side;
    return side < bar ? side : bar;
}

/* Two boxes, one on the other, without a quarter of each. */
static int far_s(int x, int y) {
    int half = TALL / 2, wide = WIDE * 4 / 5;
    int up = x > 0 && y > -half ? length(x - wide, y + half) : far_box(x, y + half, wide, half);
    int down = x < 0 && y < half ? length(x + wide, y - half) : far_box(x, y - half, wide, half);
    return up < down ? up : down;
}

/* How much of the pixel the letters cover, 0..4096. */
static int letters(int x, int y) {
    if (x < left || x >= right) return 0;
    int wide = right - left, tall = far_h * 256 + (near_h - far_h) * 256 * (x - left) / wide;      /* half of it here, in 1/256 */
    if (absolute(y - middle) * 256 > tall) return 0;
    int px = (x - left) * 16384 / wide * near_h / (tall / 32) - 1024, py = (y - middle) * 262144 / tall;
    int qx = px < 0 ? px + 540 : px - 540, qy = py < 0 ? py + 540 : py - 540;
    int far = py < 0 && px < 0 ? far_a(qx, qy) : py >= 0 && px >= 0 ? far_s(qx, qy) : far_box(qx, qy, WIDE, TALL);
    int pixel = 262144 / tall + 1, in = (THICK - far) * 4096 / pixel + 2048;
    return in < 0 ? 0 : in > 4096 ? 4096 : in;
}

/* ── The light ──────────────────────────────────────────────────────────── */

/* 0..256: is y between two lines that part to the left? They begin at the letters'
 * right side, up and down from the middle, and rise and fall by so many 1/256 a pixel. */
static int between(int x, int y, int up, int rise, int down, int fall) {
    int away = right - x, a = (y - middle + up) * 256 + away * rise, b = (middle + down - y) * 256 + away * fall;
    if (a > b) a = b;
    return a < 0 ? 0 : a > 256 ? 256 : a;
}

static int light(int x, int y) {
    if (x >= right) return 0;
    int strong = between(x, y, near_h, 77, near_h, 82) * 7 / 4 + between(x, y, screen_h / 10, 21, screen_h * 7 / 100, 40) * 3 / 4;
    return strong * (right / 3 + x) / (right / 3 + right);
}

void wallpaper_draw(canvas_t* c) {
    /* a pattern hides the steps between shades */
    static const uint8_t pattern[4][4] = { { 0, 128, 32, 160 }, { 192, 64, 224, 96 }, { 48, 176, 16, 144 }, { 240, 112, 208, 80 } };
    static const fine_t white = { { 65280, 65280, 65280 } };
    mix_stops();
    for (int j = 0; j < c->h; j++) {
        for (int i = 0; i < c->w; i++) {
            int x = c->x + i, y = c->y + j, over = letters(x, y);
            fine_t f = mix(blend(x, y), white, light(x, y));
            if (over) f = mix(f, white, over);
            uint32_t rgb = 0;
            for (int n = 0; n < 3; n++) {
                int v = (f.c[n] + pattern[y & 3][x & 3]) >> 8;
                rgb = rgb << 8 | (uint32_t)(v > 255 ? 255 : v);
            }
            c->pixels[j * c->w + i] = rgb;
        }
    }
}
