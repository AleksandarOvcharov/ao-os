/* calculator.aob: a calculator. Type or press what to work out, Enter or = gives the result.
 * Backspace takes a character back, Esc clears. Ctrl+C copies what is shown, Ctrl+V pastes. */
#include "aoui.h"
#include "shared/calc.h"

#define MAX 64
#define COLS 4
#define ROWS 6
#define SCREEN_H 104
#define PAST 3

static const char keys[ROWS * COLS + 1] = "C()<789/456*123-0.%+====";
static char typed[MAX], past[PAST][MAX + 32];
static const char* problem;
static int done;                    /* a result is shown: a digit starts a new one, a sign goes on with it */

/* The end of s, at the right side. */
static void right(int y, const char* s, uint32_t color) {
    int n = (int)ao_strlen(s), room = (ui_w - 32) / 8;
    if (n > room) s += n - room;
    if (n > room) n = room;
    ao_draw_text(ui_w - 16 - n * 8, y, s, color, UI_PAPER);
}

static int key_x(int c) { return 6 + c * (ui_w - 8) / COLS; }
static int key_y(int r) { return SCREEN_H + 6 + r * (ui_h - SCREEN_H - 8) / ROWS; }

static void draw(void) {
    ao_fill_rect(0, 0, ui_w, SCREEN_H, UI_PAPER);
    ao_fill_rect(0, SCREEN_H, ui_w, ui_h - SCREEN_H, UI_FACE);
    ao_fill_rect(0, SCREEN_H - 1, ui_w, 1, UI_SHADOW);
    for (int i = 0; i < PAST; i++) right(8 + i * 18, past[i], UI_COLOR(0x7A8296, 0x9AA1B5));
    right(72, problem ? problem : typed[0] ? typed : "0", problem ? UI_BAD : UI_TEXT);
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            char k = keys[r * COLS + c];
            int all = k == '=', x = key_x(c), y = key_y(r), w = (all ? ui_w - 2 : key_x(c + 1)) - x - 4, h = key_y(r + 1) - y - 4;
            int digit = (k >= '0' && k <= '9') || k == '.';
            const char* label = k == '<' ? "<-" : (char[2]){ k, '\0' };
            uint32_t face = all ? UI_SELECT : digit ? UI_PAPER : UI_FACE;
            if (all && c) break;
            ao_fill_rect(x, y, w, h, all ? UI_SELECT : UI_SHADOW);
            ao_fill_rect(x + 1, y + 1, w - 2, h - 2, face);
            ao_draw_text(x + (w - 8 * (int)ao_strlen(label)) / 2, y + (h - 16) / 2, label, all ? UI_SELECT_TEXT : UI_TEXT, face);
        }
}

static void work_out(void) {
    char result[32];
    if (!typed[0] || done) return;
    problem = calc(typed, result);
    if (problem) return;
    for (int i = 0; i + 1 < PAST; i++) ao_strcpy(past[i], past[i + 1]);
    ao_strcpy(past[PAST - 1], typed);
    ao_strcpy(past[PAST - 1] + ao_strlen(typed), " = ");
    ao_strcpy(past[PAST - 1] + ao_strlen(past[PAST - 1]), result);
    ao_strcpy(typed, result);
    done = 1;
}

static int belongs(int c) {
    for (const char* p = "0123456789.,+-*/()% "; *p; p++) if (*p == c) return 1;
    return 0;
}

static void press(int k) {
    int sign = k == '+' || k == '-' || k == '*' || k == '/' || k == '%';
    problem = 0;
    if (k == '=' || k == '\n') { work_out(); return; }
    if (k == 27 || k == 'C' || k == 'c' || k == AO_KEY_DELETE) typed[0] = '\0';
    else if (k == '<') k = '\b';
    if (k == UI_CTRL('v') || belongs(k) || k == '\b' || k == UI_CTRL('c')) {
        if (done && !sign && k != '\b' && k != UI_CTRL('c')) typed[0] = '\0';
        ui_line_key(typed, MAX, k);
        int n = 0;                                          /* only what can be worked out is pasted */
        for (int i = 0; typed[i]; i++) if (belongs((unsigned char)typed[i])) typed[n++] = typed[i];
        typed[n] = '\0';
        if (k == UI_CTRL('c')) return;
    }
    done = 0;
}

AO_NEEDS(0);

void _start(void) {
    if (ui_open("Calculator", 260, 372, draw) != 0) ao_exit(1);
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (e.type == UI_KEY) press(e.key);
        for (int i = 0; i < ROWS * COLS; i++)
            if (ui_hit(&e, key_x(i % COLS), key_y(i / COLS), key_x(1) - key_x(0) - 4, key_y(1) - key_y(0) - 4)) press(keys[i]);
    }
    ao_exit(0);
}
