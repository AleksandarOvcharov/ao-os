/* clock.aob: the time, a stopwatch, and a timer that beeps. 1, 2, 3 or Tab: which one, Space: start and stop, R: from the beginning.
 * "clock.aob 90" in the terminal starts with a timer of 90 seconds. */
#include "aoui.h"

#define DIGIT_W 44
#define DIGIT_H 78
#define THICK   8
#define GAP     10
#define FACE_Y  52
#define PAPER   0x141824
#define LIT     0x7EE787
#define UNLIT   0x1D2331
#define RED     0xFF7B72
#define LAPS    5

enum { CLOCK, STOPWATCH, TIMER, MODES };

static int mode, over;                  /* over: the timer has run out, and nobody has reacted */
static int running[MODES], started[MODES], before[MODES];       /* hundredths: since when, and what was counted until then */
static int goal = 5 * 60 * 100;
static int laps[LAPS], lap_count;

static char tab_names[] = "Clock|Stopwatch|Timer";
static ui_button_t tabs[MODES], buttons[5];
static char names[48];
static int button_count;

static int counted(int m) { return before[m] + (running[m] ? ao_uptime() - started[m] : 0); }

/* Writes two digits; returns where they end. */
static char* two(char* out, int v) {
    out[0] = (char)('0' + v / 10 % 10);
    out[1] = (char)('0' + v % 10);
    out[2] = '\0';
    return out + 2;
}

static void duration(char* out, int t, int with_parts) {
    if (t >= 360000) { out = two(out, t / 360000); *out++ = ':'; with_parts = 0; }
    out = two(out, t / 6000 % 60);
    *out++ = ':';
    out = two(out, t / 100 % 60);
    if (with_parts) { *out++ = '.'; two(out, t % 100); }
}

/* Every line of a digit is drawn, lit or not: nothing flickers. */
static void digit(int x, int y, int n, uint32_t lit) {
    static const uint8_t lines[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
    static const uint8_t place[7][3] = { { 0, 0, 1 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 2, 1 }, { 0, 1, 0 }, { 0, 0, 0 }, { 0, 1, 1 } };   /* right, down, lying */
    int half = (DIGIT_H - THICK) / 2;
    for (int i = 0; i < 7; i++) {
        uint32_t color = lines[n] >> i & 1 ? lit : UNLIT;
        int sx = x + place[i][0] * (DIGIT_W - THICK), sy = y + place[i][1] * half;
        if (place[i][2]) ao_fill_rect(sx + THICK + 1, sy, DIGIT_W - 2 * THICK - 2, THICK, color);
        else ao_fill_rect(sx, sy + THICK + 1, THICK, half - THICK - 2, color);
    }
}

static void face(void) {
    char text[16];
    int w = -GAP, x;
    uint32_t lit = LIT;
    if (mode == CLOCK) {
        ao_time_t t;
        ao_time(&t);
        duration(text, (t.hour * 3600 + t.minute * 60 + t.second) * 100, 0);
        if (t.hour == 0) { ao_strcpy(text + 3, text); text[0] = text[1] = '0'; text[2] = ':'; }
    } else if (mode == STOPWATCH) duration(text, counted(STOPWATCH), 1);
    else {
        int left = goal - counted(TIMER);
        duration(text, left > 0 ? left + 99 : 0, 0);
        if (over && ao_uptime() / 50 % 2) lit = RED;
    }
    for (int i = 0; text[i]; i++) w += (text[i] >= '0' && text[i] <= '9' ? DIGIT_W : THICK) + GAP;
    x = (ui_w - w) / 2;
    for (int i = 0; text[i]; i++) {
        if (text[i] >= '0' && text[i] <= '9') { digit(x, FACE_Y + 18, text[i] - '0', lit); x += DIGIT_W + GAP; continue; }
        if (text[i] == ':') ao_fill_rect(x, FACE_Y + 18 + DIGIT_H / 3 - THICK / 2, THICK, THICK, lit);
        ao_fill_rect(x, text[i] == ':' ? FACE_Y + 18 + DIGIT_H * 2 / 3 - THICK / 2 : FACE_Y + 18 + DIGIT_H - THICK, THICK, THICK, lit);
        x += THICK + GAP;
    }
}

static void centered(int y, const char* s, uint32_t color) {
    ao_draw_text((ui_w - 8 * (int)ao_strlen(s)) / 2, y, s, color, UI_FACE);
}

static void date(void) {
    static const char* const days[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
    static const char* const months[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
    char text[48];
    ao_time_t t;
    ao_time(&t);
    if (t.month < 1 || t.month > 12) return;
    int m = t.month < 3 ? t.month + 12 : t.month, y = t.month < 3 ? t.year - 1 : t.year;
    ao_strcpy(text, days[(t.day + 13 * (m + 1) / 5 + y + y / 4 - y / 100 + y / 400 + 5) % 7]);
    ao_strcpy(text + ao_strlen(text), ", ");
    ao_itoa(t.day, text + ao_strlen(text));
    ao_strcpy(text + ao_strlen(text), " ");
    ao_strcpy(text + ao_strlen(text), months[t.month - 1]);
    ao_strcpy(text + ao_strlen(text), " ");
    ao_itoa(t.year, text + ao_strlen(text));
    centered(FACE_Y + 134, text, UI_TEXT);
}

static void draw(void) {
    ao_fill_rect(0, 0, ui_w, FACE_Y, UI_FACE);
    ao_fill_rect(0, FACE_Y, ui_w, DIGIT_H + 36, PAPER);
    ao_fill_rect(0, FACE_Y + DIGIT_H + 36, ui_w, ui_h, UI_FACE);
    for (int i = 0; i < MODES; i++) {
        ui_draw_button(&tabs[i]);
        if (i == mode) ao_fill_rect(tabs[i].x, tabs[i].y + UI_BUTTON_H, tabs[i].w, 3, UI_SELECT);
    }
    ao_strcpy(names, mode == CLOCK ? "" : running[mode] ? "Stop" : "Start");
    if (mode == STOPWATCH) ao_strcpy(names + ao_strlen(names), "|Lap|Reset");
    if (mode == TIMER) ao_strcpy(names + ao_strlen(names), "|Reset|+1 min|+10 min|-1 min");
    button_count = ui_row(buttons, 5, 8, FACE_Y + DIGIT_H + 46, names);
    for (int i = 0; i < button_count; i++) ui_draw_button(&buttons[i]);
    if (mode == CLOCK) date();
    if (mode == TIMER && over) centered(FACE_Y + DIGIT_H + 84, "Time is up", UI_BAD);
    for (int i = 0; mode == STOPWATCH && i < lap_count && i < LAPS; i++) {
        char text[32] = "Lap ";
        ao_itoa(lap_count - i, text + 4);
        ao_strcpy(text + ao_strlen(text), "   ");
        duration(text + ao_strlen(text), laps[i], 1);
        centered(FACE_Y + DIGIT_H + 82 + i * 17, text, UI_TEXT);
    }
    face();
}

static void start_stop(void) {
    if (mode == CLOCK) return;
    if (mode == TIMER && counted(TIMER) >= goal) before[TIMER] = running[TIMER] = 0;
    before[mode] = counted(mode);
    started[mode] = ao_uptime();
    running[mode] = !running[mode];
}

static void reset(void) {
    before[mode] = running[mode] = 0;
    if (mode == STOPWATCH) lap_count = 0;
}

static void lap(void) {
    for (int i = LAPS - 1; i > 0; i--) laps[i] = laps[i - 1];
    laps[0] = counted(STOPWATCH);
    lap_count++;
}

static void longer(int minutes) {
    int t = goal + minutes * 6000;
    if (!running[TIMER] && t >= 6000 && t <= 99 * 6000) goal = t;
}

/* What button i of this mode does. */
static void press(int i) {
    over = 0;
    if (i == 0) start_stop();
    else if (mode == STOPWATCH) { if (i == 1) lap(); else reset(); }
    else if (i == 1) reset();
    else longer(i == 2 ? 1 : i == 3 ? 10 : -1);
}

static void key(int k) {
    over = 0;
    if (k >= '1' && k <= '3') mode = k - '1';
    if (k == '\t') mode = (mode + 1) % MODES;
    if (k == ' ' || k == '\n') start_stop();
    if (k == 'r' || k == 'R') reset();
    if ((k == 'l' || k == 'L') && mode == STOPWATCH) lap();
    if (mode == TIMER && (k == '+' || k == '=')) longer(1);
    if (mode == TIMER && k == '-') longer(-1);
}

AO_NEEDS(0);

void _start(void) {
    if (ui_open("Clock", 440, 270, draw) != 0) ao_exit(1);
    ui_every = 5;
    ui_row(tabs, MODES, 8, 12, tab_names);
    if (ao_argc() > 1) {
        int seconds = 0;
        for (const char* p = ao_argv(1); *p >= '0' && *p <= '9' && seconds < 1000; p++) seconds = seconds * 10 + *p - '0';
        if (seconds > 0 && seconds < 6000) {
            goal = seconds * 100;
            mode = TIMER;
            start_stop();
        }
    }
    draw();
    for (int beeped = 0;;) {
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE || (e.type == UI_KEY && cp1251_latin(e.key) == 'q')) break;
        if (running[TIMER] && counted(TIMER) >= goal) {
            running[TIMER] = 0;
            before[TIMER] = goal;
            over = 1;
            beeped = 0;
            mode = TIMER;
            draw();
        }
        if (over && beeped < 10 && e.type == UI_TICK) { ao_beep(beeped++ % 2 ? 660 : 880, 15); }
        if (e.type == UI_TICK) { face(); continue; }
        if (e.type == UI_KEY) key(cp1251_latin(e.key));
        for (int i = 0; i < MODES; i++) if (ui_clicked(&e, &tabs[i])) { mode = i; over = 0; }
        for (int i = 0; i < button_count; i++) if (ui_clicked(&e, &buttons[i])) { press(i); break; }
        draw();
    }
    ao_exit(0);
}
