/* Host test: the table of sheet.aob (apps/window/sheet/sheet.h). */
#include <stdio.h>
#include <string.h>
#include "shared/calc.h"
#include "cp1251.h"
#include "window/sheet/sheet.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static void set(const char* where, const char* text) { int r, c; if (sheet_ref(&where, &r, &c)) strcpy(cells[r][c], text); }

/* What the cell shows, after everything is worked out. */
static const char* get(const char* where) {
    static char out[2][40];
    static int k;
    int r = 0, c = 0;
    sheet_work();
    sheet_ref(&where, &r, &c);
    sheet_shown(r, c, 30, out[k ^= 1]);
    return out[k];
}
static const char* why(const char* where) { int r = 0, c = 0; sheet_work(); sheet_ref(&where, &r, &c); return wrong[r][c] ? wrong[r][c] : ""; }
#define IS(where, text) do { const char* g = get(where); if (strcmp(g, text) != 0) printf("%s is <%s>\n", where, g); CHECK(strcmp(g, text) == 0); } while (0)

static void formulas(void) {
    set("A1", "12"); set("A2", "0.5"); set("A3", "milk"); set("A5", "-3"); set("B1", "20%");
    set("C1", "=A1*2+a2"); IS("C1", "24.5");
    set("C2", "=SUM(A1:A9)"); IS("C2", "9.5");
    set("C3", "=avg(A1:A9)"); IS("C3", "3.16666667");
    set("C4", "=MIN(A1:A9;-7)+MAX(A9:A1)*COUNT(A1:A9)"); IS("C4", "29");
    set("C5", "=(C1+C2)/2"); IS("C5", "17");
    set("C6", "=$A$1+A$2"); IS("C6", "12.5");
    set("C7", "=A4"); IS("C7", "0");
    set("C8", "=100+B1"); IS("C8", "100.2");
    set("C9", "=SUM(1;2;SUM(3;4)"); IS("C9", "10");
    set("D1", "=A3"); IS("D1", "Error"); CHECK(strcmp(why("D1"), "A cell it uses is text") == 0);
    set("D2", "=D3"); set("D3", "=D4+1"); set("D4", "=D2");
    IS("D2", "Error"); IS("D3", "Error"); IS("D4", "Error");
    set("D5", "=D5"); CHECK(strcmp(why("D5"), "This formula needs its own result") == 0);
    set("D6", "=SUM(D5:D9)"); IS("D6", "Error");
    set("D7", "=1/0"); IS("D7", "Error");
    static const char* const bad[] = { "=", "=A0", "=A100", "=AA1", "=FOO(1)", "=SUM(A1:)", "=SUM(A1:A2", "=SUM(", "=A1A2", "=1+", "=)", "=$", "=SUM", "=AVG(Z1:Z9)", "=A1:A2" };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        set("E1", bad[i]);
        if (i == 6) IS("E1", "12.5");                       /* the last bracket may be left out, as in the calculator */
        else IS("E1", "Error");
    }
    set("E1", "");
    set("F1", "0888123456"); IS("F1", "0888123456"); set("F2", "=SUM(F1:F1)"); IS("F2", "0");
    set("F1", "2026-12-24"); IS("F2", "0"); set("F1", "1,5"); IS("F2", "1.5"); IS("F1", "1,5"); set("F1", "12 kg"); IS("F2", "0"); set("F1", "-"); IS("F2", "0");
}

static void chains(void) {
    memset(cells, 0, sizeof cells);
    for (int r = 0; r < ROWS; r++)                          /* each needs the next: 2574 in a row */
        for (int c = 0; c < COLS; c++) {
            int next = r * COLS + c + 1;
            if (next == ROWS * COLS) strcpy(cells[r][c], "1");
            else sprintf(cells[r][c], "=%c%d+1", 'A' + next % COLS, next / COLS + 1);
        }
    IS("A1", "2574");
    memset(cells, 0, sizeof cells);
    for (int r = 0; r < ROWS - 1; r++) sprintf(cells[r][0], "=SUM(A%d:A99)", r + 2);
    strcpy(cells[ROWS - 1][0], "1");
    IS("A79", "524288");
    set("B1", "=((((((((((((((((((((((((((((((1))))))))))))))))))))))))))))))"); IS("B1", "Error");
}

static void shown(void) {
    char out[40];
    memset(cells, 0, sizeof cells);
    set("A1", "=1/3"); set("A2", "=123456789012+0.5"); set("A3", "a very long text"); set("A4", "=12345678.25");
    sheet_work();
    sheet_shown(0, 0, 6, out); CHECK(strcmp(out, "0.3333") == 0);
    sheet_shown(1, 0, 6, out); CHECK(strcmp(out, "######") == 0);
    sheet_shown(1, 0, 12, out); CHECK(strcmp(out, "123456789012") == 0);
    sheet_shown(1, 0, 13, out); CHECK(strcmp(out, "123456789012") == 0);
    sheet_shown(2, 0, 6, out); CHECK(strcmp(out, "a very") == 0);
    set("A5", "абвгд"); sheet_work(); sheet_shown(4, 0, 3, out); CHECK(strcmp(out, "абв") == 0);
    sheet_shown(3, 0, 10, out); CHECK(strcmp(out, "12345678.2") == 0);
}

static void shifts(void) {
    char out[CELL_MAX];
    CHECK(sheet_shift("=A1+$B2*C$3-$D$4+SUM(A1:B9)", out, 2, 1) && strcmp(out, "=B3+$B4*D$3-$D$4+SUM(B3:C11)") == 0);
    CHECK(sheet_shift("=A1", out, -1, 0) && strcmp(out, "=?") == 0);
    CHECK(sheet_shift("A1 is text", out, 1, 1) && strcmp(out, "A1 is text") == 0);
    CHECK(!sheet_shift("=A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9"
                       "+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9+A9", out, 1, 0));
}

/* As main.c loads a file, which is in UTF-8. */
static int load(char* file, int n) { int old; n = text_from_file(file, n, n, &old); return n < 0 ? -1 : sheet_load(file, file + n); }

static void files(void) {
    static char file[SHEET_FILE_MAX], again[SHEET_FILE_MAX];
    char in[] = "\xEF\xBB\xBFname;price\r\n\"a;b\"\"c\";1,5\r\n;;\xD0\xB4\xD0\xB0\r\n";
    CHECK(load(in, (int)strlen(in)) == 0);
    CHECK(!strcmp(cells[0][1], "price") && !strcmp(cells[1][0], "a;b\"c") && !strcmp(cells[1][1], "1,5") && !strcmp(cells[2][2], "да") && !cells[2][0][0]);
    int n = sheet_save(file);
    const char* want = "name,price\n\"a;b\"\"c\",\"1,5\"\n,,\xD0\xB4\xD0\xB0\n";
    CHECK(n == (int)strlen(want) && memcmp(file, want, (size_t)n) == 0);
    for (int i = 0; i < ROWS * COLS; i++) memset(cells[i / COLS][i % COLS], '\"', CELL_MAX - 1);
    n = sheet_save(file);                                   /* as much as can be */
    CHECK(n < (int)sizeof file && memcpy(again, file, (size_t)n) && load(again, n) == 0 && sheet_save(again) == n && memcmp(file, again, (size_t)n) == 0);
    for (int i = 0; i < ROWS * COLS; i++) memset(cells[i / COLS][i % COLS], 0, CELL_MAX), memcpy(cells[i / COLS][i % COLS], "яяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяяя", 126);
    n = sheet_save(file);
    CHECK(n < (int)sizeof file && memcpy(again, file, (size_t)n) && load(again, n) == 0 && sheet_save(again) == n && memcmp(file, again, (size_t)n) == 0);
    memset(again, '\n', ROWS); again[ROWS] = 'x';
    CHECK(sheet_load(again, again + ROWS) == 0 && sheet_save(file) == 0);
    CHECK(sheet_load(again, again + ROWS + 1) == -1);
    memset(again, ',', COLS); again[COLS] = 'x';
    CHECK(sheet_load(again, again + COLS + 1) == -1);
    memset(again, 'x', CELL_MAX);
    CHECK(sheet_load(again, again + CELL_MAX) == -1);
    CHECK(sheet_load("a\0b", "a\0b" + 3) == -1);
    unsigned r = 7;                                         /* any bytes at all */
    for (int k = 0; k < 20000; k++) {
        int size = (int)(r >> 16 & 63);
        for (int i = 0; i < size; i++) { r = r * 1103515245u + 12345u; again[i] = "a1=,;\"\n\r(:A$\xD0\xB4\xFF"[(r >> 16) % 15]; }
        r = r * 1103515245u + 12345u;
        if (sheet_load(again, again + size) == 0) { sheet_work(); sheet_save(file); }
    }
}

int main(void) {
    formulas();
    chains();
    shown();
    shifts();
    files();
    if (failed) return 1;
    printf("PASS sheet (%d checks)\n", checks);
    return 0;
}
