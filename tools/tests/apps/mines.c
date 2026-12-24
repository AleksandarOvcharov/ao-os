/* Host test: the rules of mines.aob (apps/window/mines/minefield.h). */
#include <stdio.h>
#include "window/mines/minefield.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

int main(void) {
    static const int levels[3][2] = { { 9, 10 }, { 12, 24 }, { 16, 40 } };
    int fair = 1, right = 1, won = 1, lost = 1;
    for (uint32_t seed = 0; seed < 900; seed++) {
        field_t f, g;
        int size = levels[seed % 3][0], mines = levels[seed % 3][1], x = (int)(seed / 3) % size, y = (int)(seed / 7) % size, n = 0;
        field_new(&f, size, mines, seed * 2654435761u);
        field_open(&f, x, y);
        for (int j = 0; j < size; j++)
            for (int i = 0; i < size; i++) {
                if (f.cell[j][i] & F_MINE) n++;
                else if ((f.cell[j][i] & F_NEAR) != field_count(&f, i, j, F_MINE)) right = 0;
                if (f.cell[j][i] & F_OPEN && !(f.cell[j][i] & F_NEAR) && field_count(&f, i, j, F_OPEN) != field_count(&f, i, j, 255) && size > 0)
                    for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++)
                        if (field_has(&f, i + a, j + b) && !(f.cell[j + b][i + a] & F_OPEN)) right = 0;      /* all around a 0 is open */
            }
        if (n != mines || (f.cell[y][x] & (F_MINE | F_NEAR)) || f.opened < 4) fair = 0;
        g = f;
        for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) if (!(f.cell[j][i] & F_MINE)) field_open(&f, i, j);
        if (f.state != F_WON) won = 0;
        for (int j = 0; j < size && g.state == F_PLAYING; j++) for (int i = 0; i < size && g.state == F_PLAYING; i++) if (g.cell[j][i] & F_MINE) field_open(&g, i, j);
        if (g.state != F_LOST) lost = 0;
    }
    CHECK(fair); CHECK(right); CHECK(won); CHECK(lost);

    field_t f;
    field_new(&f, 9, 1, 1);                     /* one mine, placed by hand at 0,0 */
    field_flag(&f, 4, 4); CHECK(f.flags == 1); field_open(&f, 4, 4); CHECK(f.state == F_NEW);        /* a flag protects */
    field_flag(&f, 4, 4); CHECK(f.flags == 0);
    f.state = F_PLAYING; f.cell[0][0] = F_MINE; f.cell[0][1] = f.cell[1][0] = f.cell[1][1] = 1;
    field_open(&f, 1, 1); CHECK(f.opened == 1);
    field_around(&f, 1, 1); CHECK(f.opened == 1);               /* no flag yet */
    field_flag(&f, 0, 0); field_flag(&f, 1, 1); CHECK(f.flags == 1);
    field_around(&f, 1, 1); CHECK(f.state == F_WON && f.opened == 80);
    field_flag(&f, 0, 0); CHECK(f.flags == 1);                  /* nothing changes after the end */
    field_new(&f, 9, 1, 1); f.state = F_PLAYING; f.cell[0][0] = F_MINE; f.cell[0][1] = f.cell[1][0] = f.cell[1][1] = 1;
    field_open(&f, 1, 1); field_flag(&f, 1, 0); field_around(&f, 1, 1); CHECK(f.state == F_LOST);    /* the flag was wrong */
    field_open(&f, -1, 3); field_open(&f, 9, 3); CHECK(f.state == F_LOST);
    if (failed) return 1;
    printf("PASS minesweeper (%d checks)\n", checks);
    return 0;
}
