/* Host test: the rules of blocks.aob (apps/window/blocks/well.h). */
#include <stdio.h>
#include <string.h>
#include "window/blocks/well.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

int main(void) {
    well_t w;
    int four = 1, fair = 1, ends = 1, safe = 1;
    for (int k = 0; k < KINDS; k++)
        for (int t = 0; t < 4; t++) {
            int n = 0;
            for (int i = 0; i < 16; i++) n += pieces[k][t] >> i & 1;
            if (n != 4) four = 0;
        }
    CHECK(four);
    well_start(&w, 5);
    for (int round = 0; round < 50; round++) {
        int seen = 0;
        if (round == 0) w.bag = 0;                      /* begin at a full bag */
        for (int i = 0; i < KINDS; i++) seen |= 1 << well_draw_kind(&w);
        if (seen != (1 << KINDS) - 1) fair = 0;
    }
    CHECK(fair);

    for (uint32_t seed = 0; seed < 300; seed++) {       /* whole games without any sense */
        int moves = 0;
        well_start(&w, seed * 2654435761u);
        for (uint32_t r = seed; !w.over && moves < 100000; moves++) {
            r = r * 1103515245u + 12345u;
            switch (r >> 16 & 7) {
                case 0: case 1: well_move(&w, -1); break;
                case 2: case 3: well_move(&w, 1); break;
                case 4: well_turn(&w); break;
                case 5: well_drop(&w); break;
                default: well_down(&w);
            }
            if (!w.over && !well_fits(&w, w.turn, w.x, w.y)) safe = 0;
        }
        if (!w.over) ends = 0;
        well_t before = w;
        well_drop(&w); well_down(&w); well_turn(&w); well_move(&w, 1);
        if (memcmp(&before, &w, sizeof w) != 0) safe = 0;
    }
    CHECK(ends);
    CHECK(safe);

    well_start(&w, 1);                                  /* four rows at once, with a bar put upright into the gap */
    for (int y = WELL_ROWS - 4; y < WELL_ROWS; y++) for (int x = 0; x < WELL_COLUMNS - 1; x++) w.cell[y][x] = 3;
    w.cell[WELL_ROWS - 5][0] = 7;
    w.kind = 0; w.turn = 0; w.x = 3; w.y = 0;
    CHECK(well_turn(&w));
    while (well_move(&w, 1)) {}
    CHECK(well_ground(&w) == WELL_ROWS - 4);
    well_drop(&w);
    CHECK(w.lines == 4 && w.score == 800 + 2 * 16);
    int left = 0;
    for (int y = 0; y < WELL_ROWS; y++) for (int x = 0; x < WELL_COLUMNS; x++) left += w.cell[y][x] != 0;
    CHECK(left == 1 && w.cell[WELL_ROWS - 1][0] == 7);  /* what lay above has come down */
    w.lines = 25;
    CHECK(well_level(&w) == 3);

    well_start(&w, 1);                                  /* upright at the wall it still turns */
    w.kind = 0; w.turn = 1; w.x = 3; w.y = 5;
    while (well_move(&w, 1)) {}
    CHECK(well_turn(&w) && well_fits(&w, w.turn, w.x, w.y));
    if (failed) return 1;
    printf("PASS blocks (%d checks)\n", checks);
    return 0;
}
