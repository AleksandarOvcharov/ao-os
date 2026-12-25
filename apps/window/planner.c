/* planner.aob: a month, and what is written for each day; kept in planner.txt in the user's folder as "2026-12-24 text".
 * The arrows choose a day, Page Up and Page Down a month, Home is today. Type and press Enter to add
 * something ("09:00 dentist": a day is in order of time); a click chooses it and Delete removes it. */
#include "aoui.h"
#include "shared/keep.h"
#include "shared/dates.h"

#define FILE_NAME "planner.txt"
#define CELL_W 48
#define CELL_H 44
#define GRID_X 12
#define GRID_Y 66
#define SIDE_X (GRID_X + 7 * CELL_W + 16)
#define LONGEST (KEEP_LINE - 12)

static int year, month, day;            /* the chosen one */
static int now_y, now_m, now_d;
static int first;                       /* of the lines of that day */
static char typed[LONGEST + 1];
static char labels[] = "<|>|Today", side_labels[] = "Delete";
static ui_button_t buttons[3], remove_button;

static void row(int i, char* out) { ao_strcpy(out, kept[first + i] + 11); }
static ui_list_t list = { .text = row };

/* The lines are in order of the day, so those of one day are together. */
static int count_day(int y, int m, int d, int* where) {
    char date[11];
    int n = 0;
    date_text(y, m, d, date);
    for (int i = 0; i < keeps; i++) {
        int k = 0;
        while (k < 10 && kept[i][k] == date[k]) k++;
        if (k == 10 && kept[i][k] == ' ' && !n++) *where = i;
    }
    return n;
}

static void today(void) {
    ao_time_t t;
    if (ao_time(&t) != 0 || t.month < 1 || t.month > 12) return;
    now_y = t.year;
    now_m = t.month;
    now_d = t.day;
}

static void choose(int y, int m, int d) {
    if (y < 1970 || y > 2199) return;
    year = y;
    month = m;
    day = d > date_days(y, m) ? date_days(y, m) : d;
    list.at = list.top = 0;
}

static void draw_month(void) {
    int skip = date_weekday(year, month, 1), days = date_days(year, month);
    for (int i = 0; i < 7; i++) {
        char two[3] = { date_day(i)[0], date_day(i)[1], 0 };
        ao_draw_text(GRID_X + i * CELL_W + 14, GRID_Y - 20, two, i > 4 ? UI_BAD : UI_TEXT, UI_FACE);
    }
    for (int i = 0; i < 42; i++) {
        int x = GRID_X + i % 7 * CELL_W, y = GRID_Y + i / 7 * CELL_H, d = i - skip + 1, where, n;
        if (d < 1 || d > days) continue;
        int on = d == day, now = year == now_y && month == now_m && d == now_d;
        uint32_t back = on ? UI_SELECT : UI_PAPER, ink = on ? UI_SELECT_TEXT : i % 7 > 4 ? UI_BAD : UI_TEXT;
        char text[4];
        ao_fill_rect(x, y, CELL_W - 3, CELL_H - 3, now ? UI_SELECT : UI_SHADOW);
        ao_fill_rect(x + 1 + now, y + 1 + now, CELL_W - 5 - 2 * now, CELL_H - 5 - 2 * now, back);
        ao_itoa(d, text);
        ao_draw_text(x + 7, y + 5, text, ink, back);
        n = count_day(year, month, d, &where);
        for (int k = 0; k < n && k < 5; k++) ao_fill_rect(x + 7 + k * 7, y + 29, 5, 5, on ? UI_SELECT_TEXT : UI_SELECT);
    }
}

static void draw(void) {
    char title[48];
    int room = (ui_w - SIDE_X - 20) / 8, size = (int)ao_strlen(typed);
    ao_fill_rect(0, 0, ui_w, ui_h, UI_FACE);
    for (int i = 0; i < 3; i++) ui_draw_button(&buttons[i]);
    ao_strcpy(title, date_month(month));
    ao_strcpy(title + ao_strlen(title), " ");
    ao_itoa(year, title + ao_strlen(title));
    ao_draw_text(buttons[2].x + buttons[2].w + 14, 16, title, UI_TEXT, UI_FACE);
    draw_month();

    ao_strcpy(title, date_day(date_weekday(year, month, day)));
    ao_strcpy(title + ao_strlen(title), ", ");
    ao_itoa(day, title + ao_strlen(title));
    ao_strcpy(title + ao_strlen(title), " ");
    ao_strcpy(title + ao_strlen(title), date_month(month));
    ui_text(SIDE_X, 16, title, room, UI_TEXT, UI_FACE);
    list.x = SIDE_X;
    list.y = 40;
    list.w = ui_w - SIDE_X - 12;
    list.h = ui_h - 40 - 76;
    list.count = count_day(year, month, day, &first);
    ui_draw_list(&list);
    ui_box(SIDE_X, ui_h - 68, list.w, 24, 1);
    if (size) {
        char text[LONGEST + 2];
        ao_strcpy(text, typed + (size > room - 1 ? size - room + 1 : 0));
        ao_strcpy(text + ao_strlen(text), "_");
        ui_text(SIDE_X + 4, ui_h - 64, text, room, UI_TEXT, UI_PAPER);
    } else ui_text(SIDE_X + 4, ui_h - 64, "09:00 dentist   (Enter adds it)", room, UI_COLOR(0x7A8296, 0x9AA1B5), UI_PAPER);
    remove_button.x = SIDE_X;
    remove_button.y = ui_h - 36;
    ui_draw_button(&remove_button);
}

static void add(void) {
    char line[KEEP_LINE];
    int at = 0;
    date_text(year, month, day, line);
    line[10] = ' ';
    ao_strcpy(line + 11, typed);
    while (at < keeps && ao_strcmp(kept[at], line) <= 0) at++;
    if (!keep_add(at, line)) return;
    typed[0] = '\0';
    keep_save(FILE_NAME);
    count_day(year, month, day, &first);
    list.at = at - first;
}

static void remove_chosen(void) {
    if (!list.count) return;
    keep_remove(first + list.at);
    keep_save(FILE_NAME);
}

static void go_days(int by) {
    int y = year, m = month, d = day;
    date_move(&y, &m, &d, by);
    choose(y, m, d);
}

static void go_month(int by) {
    int m = month + by;
    choose(m < 1 ? year - 1 : m > 12 ? year + 1 : year, m < 1 ? 12 : m > 12 ? 1 : m, day);
}

static void key(int k) {
    if (k == AO_KEY_LEFT) go_days(-1);
    else if (k == AO_KEY_RIGHT) go_days(1);
    else if (k == AO_KEY_UP) go_days(-7);
    else if (k == AO_KEY_DOWN) go_days(7);
    else if (k == AO_KEY_PAGEUP) go_month(-1);
    else if (k == AO_KEY_PAGEDOWN) go_month(1);
    else if (k == AO_KEY_HOME) choose(now_y, now_m, now_d);
    else if (k == AO_KEY_DELETE) remove_chosen();
    else if (k == '\n') { if (typed[0]) add(); }
    else ui_line_key(typed, sizeof typed, k);
}

static void click(const ui_event_t* e) {
    int skip = date_weekday(year, month, 1);
    if (ui_clicked(e, &buttons[0])) go_month(-1);
    else if (ui_clicked(e, &buttons[1])) go_month(1);
    else if (ui_clicked(e, &buttons[2])) choose(now_y, now_m, now_d);
    else if (ui_clicked(e, &remove_button)) remove_chosen();
    else if (ui_hit(e, GRID_X, GRID_Y, 7 * CELL_W, 6 * CELL_H)) {
        int d = (e->mouse.y - GRID_Y) / CELL_H * 7 + (e->mouse.x - GRID_X) / CELL_W - skip + 1;
        if (d >= 1 && d <= date_days(year, month)) choose(year, month, d);
    } else ui_list_event(&list, e);
}

AO_NEEDS(AO_READ | AO_WRITE);

void _start(void) {
    if (ui_open("Planner", SIDE_X + 292, GRID_Y + 6 * CELL_H + 10, draw) != 0) ao_exit(1);
    ui_row(buttons, 3, 12, 12, labels);
    ui_row(&remove_button, 1, 0, 0, side_labels);
    ui_every = 6000;                        /* it may be a new day */
    now_y = 2026; now_m = now_d = 1;        /* without a clock */
    today();
    choose(now_y, now_m, now_d);
    ao_chdir("");
    if (keep_load(FILE_NAME, KEEP_LINE - 1) != 0) {
        keeps = 0;
        draw();
        ui_message("planner.txt in your folder cannot be kept by this program: it is too long, or has\nletters that would be lost. Notepad can open it.", "OK");
        ao_exit(1);
    }
    for (int i = 1; i < keeps; i++)         /* somebody may have written in the file */
        for (int k = i; k > 0 && ao_strcmp(kept[k - 1], kept[k]) > 0; k--) {
            char line[KEEP_LINE];
            ao_strcpy(line, kept[k]);
            ao_strcpy(kept[k], kept[k - 1]);
            ao_strcpy(kept[k - 1], line);
        }
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (e.type == UI_TICK) today();
        if (e.type == UI_KEY) key(e.key);
        if (e.type == UI_MOUSE) click(&e);
    }
    ao_exit(0);
}
