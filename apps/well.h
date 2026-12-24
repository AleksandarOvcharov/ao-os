/* The rules of blocks.aob, without drawing: tools/tests/blocks_test.c tests them. */
#ifndef WELL_H
#define WELL_H

#include <stdint.h>

#define WELL_COLUMNS 10
#define WELL_ROWS 20
#define KINDS  7

typedef struct {
    uint8_t cell[WELL_ROWS][WELL_COLUMNS];              /* 0, or the kind + 1 */
    int kind, turn, x, y, next;                 /* the falling piece: x, y is the corner of its 4x4 square */
    int score, lines, over;
    uint32_t seed;
    int bag;                                    /* the kinds that did not come yet: each comes once in seven */
} well_t;

/* Each piece in its four turns: 16 bits, row by row from the top left */
static const uint16_t pieces[KINDS][4] = {
    { 0x0F00, 0x2222, 0x00F0, 0x4444 }, { 0x6600, 0x6600, 0x6600, 0x6600 }, { 0x4E00, 0x4640, 0x0E40, 0x4C40 }, { 0x6C00, 0x4620, 0x06C0, 0x8C40 },
    { 0xC600, 0x2640, 0x0C60, 0x4C80 }, { 0x8E00, 0x6440, 0x0E20, 0x44C0 }, { 0x2E00, 0x4460, 0x0E80, 0xC440 } };

static inline int piece_at(int kind, int turn, int x, int y) { return pieces[kind][turn] >> (15 - y * 4 - x) & 1; }

/* The piece can be there: not in the walls, the ground or what lies. Above the top is free. */
static inline int well_fits(const well_t* w, int turn, int x, int y) {
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            if (!piece_at(w->kind, turn, i, j)) continue;
            if (x + i < 0 || x + i >= WELL_COLUMNS || y + j >= WELL_ROWS || (y + j >= 0 && w->cell[y + j][x + i])) return 0;
        }
    return 1;
}

static inline int well_draw_kind(well_t* w) {
    int kind;
    if (!w->bag) w->bag = (1 << KINDS) - 1;
    do {
        w->seed = w->seed * 1103515245u + 12345u;
        kind = (int)((w->seed >> 16) % KINDS);
    } while (!(w->bag >> kind & 1));
    w->bag &= ~(1 << kind);
    return kind;
}

static inline void well_new_piece(well_t* w) {
    w->kind = w->next;
    w->next = well_draw_kind(w);
    w->turn = 0;
    w->x = 3;
    w->y = 0;
    if (!well_fits(w, 0, w->x, w->y)) w->over = 1;
}

static inline void well_start(well_t* w, uint32_t seed) {
    *w = (well_t){ .seed = seed };
    w->next = well_draw_kind(w);
    well_new_piece(w);
}

static inline int well_level(const well_t* w) { return w->lines / 10 + 1; }

static inline int well_move(well_t* w, int by) {
    if (w->over || !well_fits(w, w->turn, w->x + by, w->y)) return 0;
    w->x += by;
    return 1;
}

/* Beside a wall it makes room for itself. */
static inline int well_turn(well_t* w) {
    static const int aside[] = { 0, -1, 1, -2, 2 };
    int turn = (w->turn + 1) % 4;
    for (int i = 0; i < 5 && !w->over; i++)
        if (well_fits(w, turn, w->x + aside[i], w->y)) { w->x += aside[i]; w->turn = turn; return 1; }
    return 0;
}

/* The piece stays where it is. Takes the full rows away and brings the next piece. */
static inline void well_lay(well_t* w) {
    static const int points[] = { 0, 100, 300, 500, 800 };
    int full = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
            if (piece_at(w->kind, w->turn, i, j) && w->y + j >= 0) w->cell[w->y + j][w->x + i] = (uint8_t)(w->kind + 1);
    for (int y = WELL_ROWS - 1; y >= 0; ) {
        int n = 0;
        for (int x = 0; x < WELL_COLUMNS; x++) n += w->cell[y][x] != 0;
        if (n < WELL_COLUMNS) { y--; continue; }
        full++;
        for (int j = y; j >= 0; j--) for (int x = 0; x < WELL_COLUMNS; x++) w->cell[j][x] = j ? w->cell[j - 1][x] : 0;
    }
    w->score += points[full] * well_level(w);
    w->lines += full;
    well_new_piece(w);
}

/* One row down. 0: it lay already, and now the next one falls. */
static inline int well_down(well_t* w) {
    if (w->over) return 0;
    if (well_fits(w, w->turn, w->x, w->y + 1)) { w->y++; return 1; }
    well_lay(w);
    return 0;
}

/* The row where it would land. */
static inline int well_ground(const well_t* w) {
    int y = w->y;
    while (well_fits(w, w->turn, w->x, y + 1)) y++;
    return y;
}

static inline void well_drop(well_t* w) {
    if (w->over) return;
    int y = well_ground(w);
    w->score += 2 * (y - w->y);
    w->y = y;
    well_lay(w);
}

#endif
