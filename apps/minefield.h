/* The rules of mines.aob, without drawing: tools/tests/mines_test.c tests them. */
#ifndef MINEFIELD_H
#define MINEFIELD_H

#include <stdint.h>

#define FIELD_MAX 16
#define F_NEAR 15               /* these bits: how many mines are around it */
#define F_MINE 16
#define F_OPEN 32
#define F_FLAG 64

enum { F_NEW, F_PLAYING, F_WON, F_LOST };

typedef struct {
    int size, mines, state, flags, opened;
    uint32_t seed;
    uint8_t cell[FIELD_MAX][FIELD_MAX];         /* [y][x] */
} field_t;

static inline void field_new(field_t* f, int size, int mines, uint32_t seed) {
    *f = (field_t){ .size = size, .mines = mines, .seed = seed };
}

static inline int field_has(const field_t* f, int x, int y) { return x >= 0 && y >= 0 && x < f->size && y < f->size; }

static inline int field_count(const field_t* f, int x, int y, int bit) {
    int n = 0;
    for (int j = y - 1; j <= y + 1; j++)
        for (int i = x - 1; i <= x + 1; i++) if (field_has(f, i, j) && f->cell[j][i] & bit) n++;
    return n;
}

/* The mines are placed after the first click: never there or beside it. */
static inline void field_fill(field_t* f, int x, int y) {
    for (int left = f->mines; left > 0; ) {
        f->seed = f->seed * 1103515245u + 12345u;
        int at = (int)((f->seed >> 8) % (uint32_t)(f->size * f->size)), i = at % f->size, j = at / f->size;
        if (f->cell[j][i] & F_MINE || (i >= x - 1 && i <= x + 1 && j >= y - 1 && j <= y + 1)) continue;
        f->cell[j][i] |= F_MINE;
        left--;
    }
    for (int j = 0; j < f->size; j++)
        for (int i = 0; i < f->size; i++) f->cell[j][i] |= (uint8_t)(f->cell[j][i] & F_MINE ? 0 : field_count(f, i, j, F_MINE));
    f->state = F_PLAYING;
}

/* Opens a place and, where no mine is near, everything around it. */
static inline void field_open(field_t* f, int x, int y) {
    uint8_t todo[FIELD_MAX * FIELD_MAX];
    int n = 0;
    if (f->state > F_PLAYING || !field_has(f, x, y) || f->cell[y][x] & (F_OPEN | F_FLAG)) return;
    if (f->state == F_NEW) field_fill(f, x, y);
    f->cell[y][x] |= F_OPEN;
    if (f->cell[y][x] & F_MINE) { f->state = F_LOST; return; }
    f->opened++;
    todo[n++] = (uint8_t)(y * FIELD_MAX + x);
    while (n) {
        int at = todo[--n], cx = at % FIELD_MAX, cy = at / FIELD_MAX;
        if (f->cell[cy][cx] & F_NEAR) continue;
        for (int j = cy - 1; j <= cy + 1; j++)
            for (int i = cx - 1; i <= cx + 1; i++) {
                if (!field_has(f, i, j) || f->cell[j][i] & (F_OPEN | F_FLAG)) continue;
                f->cell[j][i] |= F_OPEN;
                f->opened++;
                todo[n++] = (uint8_t)(j * FIELD_MAX + i);
            }
    }
    if (f->opened == f->size * f->size - f->mines) f->state = F_WON;
}

static inline void field_flag(field_t* f, int x, int y) {
    if (f->state > F_PLAYING || !field_has(f, x, y) || f->cell[y][x] & F_OPEN) return;
    f->cell[y][x] ^= F_FLAG;
    f->flags += f->cell[y][x] & F_FLAG ? 1 : -1;
}

/* A click on an open number with as many flags around it: opens the others. */
static inline void field_around(field_t* f, int x, int y) {
    if (f->state != F_PLAYING || !field_has(f, x, y) || !(f->cell[y][x] & F_OPEN)) return;
    if (field_count(f, x, y, F_FLAG) != (f->cell[y][x] & F_NEAR)) return;
    for (int j = y - 1; j <= y + 1; j++) for (int i = x - 1; i <= x + 1; i++) field_open(f, i, j);
}

#endif
