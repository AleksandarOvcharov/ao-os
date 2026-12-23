/* snake.aob: The arrows or W A S D steer, Q quits. Needs a graphics mode. */
#include "ao.h"

#define CELL 16
#define TOP 32                      /* the score line */
#define MAXLEN 8192

static ao_screen_t scr;
static int gw, gh, len, dx, dy, foodx, foody, score;
static int sx[MAXLEN], sy[MAXLEN];  /* sx[0] is the head */
static unsigned seed;

static int rnd(int n) {
    seed = seed * 1103515245u + 12345u;
    return (int)((seed >> 16) % (unsigned)n);
}

static void cell(int x, int y, uint32_t rgb) {
    ao_fill_rect(x * CELL + 1, TOP + y * CELL + 1, CELL - 2, CELL - 2, rgb);
}

static void show_score(void) {
    char text[32] = "score ";
    ao_itoa(score, text + 6);
    ao_draw_text(8, 8, text, 0xFFFFFF, 0x000000);
}

static int on_snake(int x, int y) {
    for (int i = 0; i < len; i++) if (sx[i] == x && sy[i] == y) return 1;
    return 0;
}

static void place_food(void) {
    do { foodx = rnd(gw); foody = rnd(gh); } while (on_snake(foodx, foody));
    cell(foodx, foody, 0xFF5555);
}

/* One game. 1 if the player wants another. */
static int play(void) {
    ao_fill_rect(0, 0, scr.width, scr.height, 0x000000);
    ao_fill_rect(0, TOP - 2, gw * CELL, 2, 0x555555);
    len = 3; dx = 1; dy = 0; score = 0;
    for (int i = 0; i < len; i++) { sx[i] = gw / 2 - i; sy[i] = gh / 2; cell(sx[i], sy[i], 0x55FF55); }
    place_food();
    show_score();

    for (;;) {
        int key = ao_getkey();
        if (key == 'q' || key == 'Q') return 0;
        if ((key == 'w' || key == 'W' || key == AO_KEY_UP) && dy == 0) { dx = 0; dy = -1; }
        else if ((key == 's' || key == 'S' || key == AO_KEY_DOWN) && dy == 0) { dx = 0; dy = 1; }
        else if ((key == 'a' || key == 'A' || key == AO_KEY_LEFT) && dx == 0) { dx = -1; dy = 0; }
        else if ((key == 'd' || key == 'D' || key == AO_KEY_RIGHT) && dx == 0) { dx = 1; dy = 0; }

        int nx = sx[0] + dx, ny = sy[0] + dy;
        int eat = nx == foodx && ny == foody;
        if (nx < 0 || ny < 0 || nx >= gw || ny >= gh || on_snake(nx, ny)) {
            ao_draw_text(8 + 12 * 8, 8, "game over - Enter: again   Q: quit", 0xFF5555, 0x000000);
            for (;;) {
                key = ao_getchar();
                if (key == '\n') return 1;
                if (key == 'q' || key == 'Q' || key == 27) return 0;
            }
        }
        if (!eat) cell(sx[len - 1], sy[len - 1], 0x000000);
        else if (len < MAXLEN) len++;
        for (int i = len - 1; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
        sx[0] = nx; sy[0] = ny;
        cell(nx, ny, 0x55FF55);
        if (eat) { score++; show_score(); place_food(); }
        ao_sleep_ticks(8);
    }
}

void _start(void) {
    if (ao_screen(&scr) != 0) {
        ao_println("snake needs a graphics mode");
        ao_exit(1);
    }
    gw = scr.width / CELL;
    gh = (scr.height - TOP) / CELL;
    seed = (unsigned)ao_uptime() * 2654435761u;

    while (play()) { }
    ao_exit(0);
}
