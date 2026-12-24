/* sheet.aob [file]: a table of 26 columns and 99 rows with formulas, kept as CSV. Typing writes in the chosen
 * cell; Enter changes what is there. "=A1*2+SUM(B1:B9)": also AVG, MIN, MAX, COUNT; "$A$1" stays when copied.
 * Ctrl+C, Ctrl+X, Ctrl+V copy, cut and paste a cell; Ctrl+D copies the one above; Ctrl+S saves. */
#include "aoui.h"
#include "shared/calc.h"
#include "sheet.h"

#define TOP    62                       /* the buttons, and the cell's text */
#define FOOT   22
#define NUMBERS 28                      /* the rows' numbers */
#define COL_W  88
#define ROW_H  20

static int at_row, at_col, top, left;   /* the chosen cell; the first one seen */
static int editing, dirty;
static int row_start = -1;              /* the column where Tab began: Enter goes back to it */
static char typed[CELL_MAX];
static char copied[CELL_MAX];           /* and where from, so that formulas move with it */
static int copied_row, copied_col;
static char name[256];
static char labels[] = "New|Open|Save|Save as";
static ui_button_t buttons[4];
static char file_text[SHEET_FILE_MAX + 1];

static int cols_seen(void) { int n = (ui_w - NUMBERS) / COL_W; return n < 1 ? 1 : n; }
static int rows_seen(void) { int n = (ui_h - TOP - ROW_H - FOOT) / ROW_H; return n < 1 ? 1 : n; }

static void name_of(int row, int col, char* out) {
    out[0] = (char)('A' + col);
    ao_itoa(row + 1, out + 1);
}

static void draw(void) {
    char text[80];
    int room = (ui_w - 56) / 8, cols = cols_seen(), rows = rows_seen();
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    for (int i = 0; i < 4; i++) ui_draw_button(&buttons[i]);
    int x = buttons[3].x + buttons[3].w + 12;
    text[0] = dirty ? '*' : ' ';
    text[1] = ' ';
    ao_strcpy(text + 2, "(no name)");
    if (name[0]) for (int i = 0; i < 70; i++) if (!(text[2 + i] = name[i])) break;
    text[72] = '\0';
    ui_text(x, 10, text, (ui_w - x) / 8, UI_TEXT, UI_FACE);
    name_of(at_row, at_col, text);
    ui_text(8, 38, text, 4, UI_TEXT, UI_FACE);
    ui_box(42, 34, ui_w - 48, 24, 1);
    ao_strcpy(text, editing ? typed : cells[at_row][at_col]);
    if (editing) ao_strcpy(text + ao_strlen(text), "_");
    int size = (int)ao_strlen(text);
    ui_text(46, 38, text + (size > room ? size - room : 0), room, UI_TEXT, UI_PAPER);

    ao_fill_rect(0, TOP, ui_w, ui_h - TOP, UI_FACE);
    for (int c = left; c < COLS && c < left + cols; c++) {
        char letter[2] = { (char)('A' + c), 0 };
        ao_draw_text(NUMBERS + (c - left) * COL_W + 40, TOP + 2, letter, c == at_col ? UI_SELECT : UI_TEXT, UI_FACE);
    }
    for (int r = top; r < ROWS && r < top + rows; r++) {
        int y = TOP + ROW_H + (r - top) * ROW_H;
        ao_itoa(r + 1, text);
        ao_draw_text(NUMBERS - 6 - 8 * (int)ao_strlen(text), y + 2, text, r == at_row ? UI_SELECT : UI_TEXT, UI_FACE);
        for (int c = left; c < COLS && c < left + cols; c++) {
            int on = r == at_row && c == at_col, width = (COL_W - 8) / 8;
            x = NUMBERS + (c - left) * COL_W;
            ao_fill_rect(x, y, COL_W, ROW_H, on ? UI_SELECT : UI_COLOR(0xD4DAE6, 0x2E3548));
            ao_fill_rect(x + 2 * on, y + 2 * on, COL_W - 1 - 3 * on, ROW_H - 1 - 3 * on, UI_PAPER);
            sheet_shown(r, c, width, text);
            size = (int)ao_strlen(text);
            ao_draw_text(kinds[r][c] == NUMBER && !wrong[r][c] ? x + COL_W - 5 - 8 * size : x + 4, y + 2, text, wrong[r][c] ? UI_BAD : UI_TEXT, UI_PAPER);
        }
    }
    const char* why = wrong[at_row][at_col];
    ui_text(8, ui_h - FOOT + 3, why ? why : editing && typed[0] == '=' ? "+ - * / ( ) A1 SUM(A1:A9) AVG MIN MAX COUNT; a click adds a cell" :
            "Type to write, Enter changes a cell, = begins a formula", (ui_w - 16) / 8, why ? UI_BAD : UI_TEXT, UI_FACE);
}

static void choose(int row, int col) {
    at_row = row < 0 ? 0 : row >= ROWS ? ROWS - 1 : row;
    at_col = col < 0 ? 0 : col >= COLS ? COLS - 1 : col;
    if (at_row < top) top = at_row;
    if (at_row >= top + rows_seen()) top = at_row - rows_seen() + 1;
    if (at_col < left) left = at_col;
    if (at_col >= left + cols_seen()) left = at_col - cols_seen() + 1;
}

static void put_text(const char* text) {
    if (ao_strcmp(cells[at_row][at_col], text) == 0) return;
    ao_strcpy(cells[at_row][at_col], text);
    dirty = 1;
    sheet_work();
}

/* What was typed goes into the cell. */
static void end_typing(void) {
    if (editing) put_text(typed);
    editing = 0;
}

static void clear(void) {
    for (int i = 0; i < ROWS * COLS; i++) cells[i / COLS][i % COLS][0] = '\0';
    name[0] = '\0';
    dirty = editing = 0;
    top = left = 0;
    choose(0, 0);
    sheet_work();
}

static void load(const char* file) {
    int fd = ao_open(file), n = 0, got;
    if (fd < 0) { ui_message("The file cannot be opened.", "OK"); return; }
    clear();
    while (n < SHEET_FILE_MAX && (got = ao_read(fd, file_text + n, (uint32_t)(SHEET_FILE_MAX - n))) > 0) n += got;
    ao_close(fd);
    int full = n == SHEET_FILE_MAX, lost = 0, size = utf8_to_cp1251(file_text, n, 0);
    if (size < 0) lost = (size = utf8_to_cp1251(file_text, n, 1)) >= 0;     /* below 0: it is in that page already */
    if (size >= 0) n = size;
    if (full || sheet_load(file_text, file_text + n) != 0) {
        clear();
        ui_message("This is no table, or it is too big: there is room\nfor 26 columns, 99 rows and 63 letters in a cell.", "OK");
        return;
    }
    if (lost) ui_message("Some characters are not known here and became '?'.\nSave under another name to keep the file as it is.", "OK");
    else ao_strcpy(name, file);
    sheet_work();
}

/* 1 if the table is in the file now. */
static int save(int ask_name) {
    char file[256];
    end_typing();
    ao_strcpy(file, name[0] ? name : "table.csv");
    if (ask_name || !name[0]) {
        if (!ui_ask("Save as:", file, sizeof file)) return 0;
        int fd = ao_strcmp(file, name) != 0 ? ao_open(file) : -1;
        if (fd >= 0) {
            ao_close(fd);
            if (ui_message("This file exists. Replace it?", "Yes|No") != 0) return 0;
        }
    }
    if (ao_write_file(file, file_text, (uint32_t)sheet_save(file_text)) != 0) { ui_message("The file could not be saved.\nThe table is still here.", "OK"); return 0; }
    ao_strcpy(name, file);
    dirty = 0;
    return 1;
}

/* 1 if the table may go: it is saved, or the user does not want it. */
static int may_lose(void) {
    end_typing();
    if (!dirty) return 1;
    int answer = ui_message("Save the changes?", "Yes|No|Cancel");
    return answer == 1 || (answer == 0 && save(0));
}

static void open_file(void) {
    char file[256] = "";
    if (may_lose() && ui_ask("Open:", file, sizeof file)) load(file);
}

static void copy(void) {
    ao_strcpy(copied, cells[at_row][at_col]);
    copied_row = at_row;
    copied_col = at_col;
    ao_clip_set(copied, (uint32_t)ao_strlen(copied));
}

static void put_moved(const char* text, int rows, int cols) {
    char moved[CELL_MAX];
    if (sheet_shift(text, moved, rows, cols)) put_text(moved);
    else ui_message("The formula gets too long.", "OK");
}

static void paste(void) {
    char text[CELL_MAX] = "";
    ui_line_key(text, sizeof text, UI_CTRL('v'));
    if (copied[0] && ao_strcmp(text, copied) == 0) put_moved(copied, at_row - copied_row, at_col - copied_col);
    else put_text(text);
}

static void start_typing(const char* with) { ao_strcpy(typed, with); editing = 1; }

static void key(int k) {
    int row = at_row, col = at_col, start = row_start;
    if (k == UI_CTRL('s')) { save(0); return; }
    if (k == UI_CTRL('o')) { open_file(); return; }
    if (editing && k == 27) { editing = 0; return; }
    if (k == '\n' && !editing) { start_typing(cells[at_row][at_col]); return; }
    if (k == '\n') { row++; if (start >= 0) col = start; }
    else if (k == AO_KEY_DOWN) row++;
    else if (k == AO_KEY_UP) row--;
    else if (k == '\t') { if (start < 0) row_start = col; col++; }
    else if (k == AO_KEY_RIGHT) col++;
    else if (k == AO_KEY_LEFT) col--;
    else if (k == AO_KEY_PAGEDOWN) row += rows_seen();
    else if (k == AO_KEY_PAGEUP) row -= rows_seen();
    else if (k == AO_KEY_HOME) col = 0;
    else {
        if (editing) ui_line_key(typed, sizeof typed, k);
        else if (k == AO_KEY_DELETE || k == '\b') put_text("");
        else if (k == UI_CTRL('c')) copy();
        else if (k == UI_CTRL('x')) { copy(); put_text(""); }
        else if (k == UI_CTRL('v')) paste();
        else if (k == UI_CTRL('d')) { if (at_row) put_moved(cells[at_row - 1][at_col], 1, 0); }
        else if (cp1251_is_text(k)) { char first[2] = { (char)k, 0 }; start_typing(first); }
        return;
    }
    if (k != '\t') row_start = -1;
    end_typing();
    choose(row, col);
}

/* A cell was clicked: chosen, or put into the formula that is being typed. */
static void click_cell(const ui_event_t* e) {
    int row = top + (e->mouse.y - TOP - ROW_H) / ROW_H, col = left + (e->mouse.x - NUMBERS) / COL_W, n = (int)ao_strlen(typed);
    if (row >= ROWS || col >= COLS) return;
    char last = n ? typed[n - 1] : 0;
    if (editing && typed[0] == '=' && (last == '=' || last == '+' || last == '-' || last == '*' || last == '/' || last == '(' || last == ':' || last == ';')) {
        if (n + 4 <= CELL_MAX) name_of(row, col, typed + n);
        return;
    }
    row_start = -1;
    end_typing();
    choose(row, col);
}

AO_NEEDS(AO_READ | AO_WRITE);

void _start(void) {
    if (ui_open("Sheet", NUMBERS + 7 * COL_W + 4, TOP + ROW_H * 18 + FOOT, draw) != 0) ao_exit(1);
    ui_row(buttons, 4, 6, 5, labels);
    clear();
    if (ao_argc() > 1) { draw(); load(ao_argv(1)); }
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) { if (may_lose()) break; continue; }
        if (e.type == UI_RESIZE) choose(at_row, at_col);
        if (e.type == UI_KEY) key(e.key);
        if (ui_clicked(&e, &buttons[0])) { if (may_lose()) clear(); }
        else if (ui_clicked(&e, &buttons[1])) open_file();
        else if (ui_clicked(&e, &buttons[2])) save(0);
        else if (ui_clicked(&e, &buttons[3])) save(1);
        else if (ui_hit(&e, 42, 34, ui_w - 48, 24)) { if (!editing) start_typing(cells[at_row][at_col]); }
        else if (ui_hit(&e, NUMBERS, TOP + ROW_H, cols_seen() * COL_W, rows_seen() * ROW_H)) click_cell(&e);
        if (e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_WHEEL) {
            top += 3 * e.mouse.button;
            if (top > ROWS - rows_seen()) top = ROWS - rows_seen();
            if (top < 0) top = 0;
        }
    }
    ao_exit(0);
}
