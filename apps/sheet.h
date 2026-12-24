/* The table of sheet.aob, without its window: what the cells come to, moving formulas and CSV files.
 * tools/tests/sheet_test.c tests it. Include calc.h and letters.h before. */
#ifndef SHEET_H
#define SHEET_H

#define COLS 26
#define ROWS 99
#define CELL_MAX 64

enum { EMPTY, TEXT, NUMBER };

static char cells[ROWS][COLS][CELL_MAX];        /* what was typed: text, a number, or "=" and a formula */
static calc_t values[ROWS][COLS];
static const char* wrong[ROWS][COLS];           /* why a formula has no value, or 0 */
static uint8_t kinds[ROWS][COLS];
static uint8_t states[ROWS][COLS];              /* 0, 1: others are worked out for it, 2: done */
static int needed;                              /* the cell a formula has to wait for, or -1 */

static int is_letter(char c) { return (c | 32) >= 'a' && (c | 32) <= 'z'; }
static int is_digit(char c) { return c >= '0' && c <= '9'; }

/* "B12", "$B$12". 1, and *p after it. */
static int sheet_ref(const char** p, int* row, int* col) {
    const char* s = *p;
    int r = 0, n = 0;
    if (*s == '$') s++;
    if (!is_letter(*s)) return 0;
    *col = (*s++ | 32) - 'a';
    if (*s == '$') s++;
    for (; is_digit(*s) && n < 3; n++) r = r * 10 + *s++ - '0';
    if (r < 1 || r > ROWS || is_digit(*s) || is_letter(*s) || *s == '(') return 0;
    *row = r - 1;
    *p = s;
    return 1;
}

static calc_t sheet_value(calc_state_t* s, int row, int col) {
    if (s->error) return 0;
    if (states[row][col] == 1) return calc_fail(s, "This formula needs its own result");
    if (!states[row][col]) { needed = row * COLS + col; return calc_fail(s, "wait"); }
    if (wrong[row][col]) return calc_fail(s, "A cell it uses has no value");
    return values[row][col];
}

static void skip_spaces(calc_state_t* s) { while (*s->at == ' ') s->at++; }

/* SUM(A1:A9; 5), and the same with AVG, MIN, MAX and COUNT. Text and empty cells of a range do not count. */
static calc_t sheet_function(calc_state_t* s, const char* name) {
    static const char* const names[] = { "sum", "avg", "min", "max", "count" };
    int which = 0, count = 0;
    calc_t sum = 0, low = 0, high = 0;
    for (; which < 5; which++) {
        int k = 0;
        while (names[which][k] && names[which][k] == name[k]) k++;
        if (names[which][k] == name[k]) break;
    }
    if (which == 5) return calc_fail(s, "There is SUM, AVG, MIN, MAX and COUNT");
    if (++s->depth > CALC_DEPTH) return calc_fail(s, "This is too deep");
    for (s->at++; !s->error; s->at++) {
        int r0, c0, r1, c1, range = 0;
        skip_spaces(s);
        const char* p = s->at;
        if (sheet_ref(&p, &r0, &c0) && *p == ':') {
            p++;
            if (!sheet_ref(&p, &r1, &c1)) return calc_fail(s, "A range is like A1:B9");
            s->at = p;
            range = 1;
        } else r0 = r1 = c0 = c1 = 0;
        if (r0 > r1) { int t = r0; r0 = r1; r1 = t; }
        if (c0 > c1) { int t = c0; c0 = c1; c1 = t; }
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1 && !s->error; c++) {
                calc_t v = range ? sheet_value(s, r, c) : calc_sum(s);
                if (s->error || (range && kinds[r][c] != NUMBER)) continue;
                if (!count || v < low) low = v;
                if (!count || v > high) high = v;
                sum = calc_checked(s, sum + v);
                count++;
            }
        skip_spaces(s);
        if (*s->at != ';' && *s->at != ',') break;
    }
    if (s->error) return 0;
    if (*s->at == ')') s->at++;
    else if (*s->at) return calc_fail(s, "This cannot be read");
    s->depth--;
    s->percent = 0;
    if (which == 1 && !count) return calc_fail(s, "There are no numbers in it");
    return which == 0 ? sum : which == 1 ? calc_ratio(sum, count) : which == 2 ? low : which == 3 ? high : (calc_t)count * CALC_ONE;
}

static calc_t sheet_name(calc_state_t* s) {
    char name[8];
    int row, col, n = 0;
    if (sheet_ref(&s->at, &row, &col)) {
        calc_t v = sheet_value(s, row, col);
        return !s->error && kinds[row][col] == TEXT ? calc_fail(s, "A cell it uses is text") : v;
    }
    for (; is_letter(s->at[n]) && n < 7; n++) name[n] = (char)(s->at[n] | 32);
    name[n] = '\0';
    if (!n || s->at[n] != '(') return calc_fail(s, "Cells are A1 to Z99");
    s->at += n;
    return sheet_function(s, name);
}

/* "-12.5", "1,5", "20%" are numbers; "0888", "2026-12-24" and "12 kg" are not. */
static int sheet_number(const char* text, calc_t* v) {
    int digits = 0;
    for (const char* p = text; *p; p++) {
        if (is_digit(*p)) digits++;
        else if (*p != '.' && *p != ',' && *p != '%' && !(*p == '-' && p == text)) return 0;
    }
    const char* first = text + (*text == '-');
    if (!digits || (first[0] == '0' && is_digit(first[1]))) return 0;
    calc_state_t s = { text, 0, 0, 0 };
    *v = calc_value(&s);
    return !s.error && !*s.at;
}

/* Works one cell out. 0 if another one is needed first. */
static int sheet_cell(int row, int col) {
    const char* text = cells[row][col];
    values[row][col] = 0;
    wrong[row][col] = 0;
    kinds[row][col] = !*text ? EMPTY : *text == '=' || sheet_number(text, &values[row][col]) ? NUMBER : TEXT;
    if (*text == '=') {
        calc_state_t s = { text + 1, 0, 0, 0 };
        needed = -1;
        values[row][col] = calc_sum(&s);
        if (!s.error && *s.at) calc_fail(&s, "This cannot be read");
        if (needed >= 0) return 0;
        wrong[row][col] = s.error;
    }
    states[row][col] = 2;
    return 1;
}

/* Works everything out. What a formula needs comes first, by a list and not by calls in calls: the stack is small. */
static void sheet_work(void) {
    static short waiting[ROWS * COLS];
    calc_name = sheet_name;
    for (int i = 0; i < ROWS * COLS; i++) states[i / COLS][i % COLS] = 0;
    for (int i = 0; i < ROWS * COLS; i++) {
        int n = 0;
        if (states[i / COLS][i % COLS]) continue;
        waiting[n++] = (short)i;
        while (n) {
            int r = waiting[n - 1] / COLS, c = waiting[n - 1] % COLS;
            states[r][c] = 1;
            if (sheet_cell(r, c)) n--;
            else waiting[n++] = (short)needed;
        }
    }
}

/* What is seen in a cell of width characters. */
static void sheet_shown(int row, int col, int width, char* out) {
    const char* text = cells[row][col];
    char number[32];
    int n = 0, point = -1;
    if (wrong[row][col]) text = "Error";
    else if (*text == '=') { calc_text(values[row][col], number); text = number; }
    for (; text[n]; n++) if (text[n] == '.' && point < 0) point = n;
    if (text == number && n > width) {                      /* fewer places, or no room at all */
        if (point < 0 || point > width) { for (n = 0; n < width; n++) number[n] = '#'; }
        else n = point + 1 >= width ? point : width;
    }
    if (n > width) n = width;
    for (int i = 0; i < n; i++) out[i] = text[i];
    out[n] = '\0';
}

/* The formula as it is when copied so many rows and columns on. 0 if it gets too long. */
static int sheet_shift(const char* in, char out[CELL_MAX], int rows, int cols) {
    int n = 0, formula = *in == '=';
    char before = 0;
    while (*in) {
        const char* p = in;
        int r, c;
        if (formula && !is_letter(before) && !is_digit(before) && sheet_ref(&p, &r, &c)) {
            int fix_col = *in == '$', fix_row = in[fix_col + 1] == '$';
            if (!fix_col) c += cols;
            if (!fix_row) r += rows;
            if (n + 6 > CELL_MAX) return 0;
            if (r < 0 || r >= ROWS || c < 0 || c >= COLS) out[n++] = '?';       /* outside: it cannot be read then */
            else {
                if (fix_col) out[n++] = '$';
                out[n++] = (char)('A' + c);
                if (fix_row) out[n++] = '$';
                if (r + 1 >= 10) out[n++] = (char)('0' + (r + 1) / 10);
                out[n++] = (char)('0' + (r + 1) % 10);
            }
            before = '0';
            in = p;
            continue;
        }
        if (n + 1 >= CELL_MAX) return 0;
        before = *in;
        out[n++] = *in++;
    }
    out[n] = '\0';
    return 1;
}

/* Reads a CSV file, with ',' or ';' between the cells. 0, or -1 if it has more than fits: nothing is lost by saving then. */
static int sheet_load(const char* p, const char* end) {
    int commas = 0, semicolons = 0, quoted = 0, r = 0, c = 0;
    for (int i = 0; i < ROWS * COLS; i++) cells[i / COLS][i % COLS][0] = '\0';
    if (end - p >= 3 && (uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) p += 3;
    for (const char* q = p; q < end && (quoted || *q != '\n'); q++) {
        if (*q == '"') quoted = !quoted;
        else if (!quoted) { commas += *q == ','; semicolons += *q == ';'; }
    }
    char between = semicolons > commas ? ';' : ',';
    while (p < end) {
        int n = 0, last;
        quoted = *p == '"';
        if (quoted) p++;
        for (; p < end; ) {
            if (quoted && *p == '"') {
                if (p + 1 < end && p[1] == '"') p++;
                else { quoted = 0; p++; continue; }
            } else if (!quoted && (*p == between || *p == '\n' || *p == '\r')) break;
            if (!*p) return -1;
            int code = utf8_get(&p, end), letter = code > 0 ? letter_of(code) : 0;
            if (r >= ROWS || c >= COLS || n >= CELL_MAX - 1) return -1;
            cells[r][c][n++] = code == '\n' || code == '\r' ? ' ' : (char)(letter ? letter : '?');
            cells[r][c][n] = '\0';
        }
        while (p < end && *p == '\r') p++;
        last = p >= end || *p == '\n';
        if (p < end) p++;
        if (last) { r++; c = 0; } else c++;
    }
    return 0;
}

/* Everything that sheet_save() may write */
#define SHEET_FILE_MAX (ROWS * COLS * (CELL_MAX * 3 + 3))

/* Writes the table as CSV. Its size. */
static int sheet_save(char* out) {
    int n = 0, rows = ROWS;
    for (int c, empty = 1; rows && empty; rows -= empty) for (c = 0; c < COLS; c++) if (cells[rows - 1][c][0]) empty = 0;
    for (int r = 0; r < rows; r++) {
        int cols = COLS;
        while (cols && !cells[r][cols - 1][0]) cols--;
        for (int c = 0; c < cols; c++) {
            int quote = 0;
            for (const char* p = cells[r][c]; *p; p++) if (*p == ',' || *p == ';' || *p == '"') quote = 1;
            if (c) out[n++] = ',';
            if (quote) out[n++] = '"';
            for (const char* p = cells[r][c]; *p; p++) {
                if (*p == '"') out[n++] = '"';
                n += utf8_put(out + n, letter_code((unsigned char)*p));
            }
            if (quote) out[n++] = '"';
        }
        out[n++] = '\n';
    }
    return n;
}

#endif
