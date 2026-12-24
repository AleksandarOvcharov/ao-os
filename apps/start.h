/* The browser's start page: the name in large letters, a search field and round shortcuts. Include aoui.h before. */
#ifndef START_H
#define START_H

#define START_W 520
#define START_TALL 200                    /* the picture: the name and the field */
#define FIELD_Y 138
#define FIELD_H 48
#define SPOT    48                      /* a shortcut's circle */
#define SPOT_W  104

static const struct { const char *name, *letter, *url; uint32_t color; } shortcuts[] = {
    { "Wikipedia", "W", "https://en.wikipedia.org/wiki/Main_Page", 0x4A5672 },
    { "\xD3\xE8\xEA\xE8\xEF\xE5\xE4\xE8\xFF", "\xD3", "https://bg.wikipedia.org/", 0x2E8B57 },
    { "Hacker News", "Y", "https://news.ycombinator.com/", 0xE8702A },
    { "GitHub", "G", "https://github.com/AleksandarOvcharov/ao-os", 0x7048C0 },
    { "Keys", "?", "about:keys", 0x148C94 },
};
#define SHORTCUTS (int)(sizeof shortcuts / sizeof shortcuts[0])

/* All of this is in quarters of a pixel: 16 points in a pixel make the edges smooth. */
static int in_disc(int x, int y, int cx, int cy, int r) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; }
static int in_ring(int x, int y, int cx, int cy, int r, int in) { return in_disc(x, y, cx, cy, r) && !in_disc(x, y, cx, cy, in); }

static int in_round(int x, int y, int x0, int y0, int x1, int y1, int r) {
    int cx = x < x0 + r ? x0 + r : x > x1 - r ? x1 - r : x, cy = y < y0 + r ? y0 + r : y > y1 - r ? y1 - r : y;
    return x >= x0 && x <= x1 && y >= y0 && y <= y1 && in_disc(x, y, cx, cy, r);
}

/* A letter 96 pixels high; x from its left side. */
static int in_letter(char c, int x, int y) {
    if (y < 0 || y > 384) return 0;
    if (c == 'O') return in_ring(x, y, 192, 192, 192, 122);
    if (c == 'A') {
        int half = 34 + y * 150 / 384, away = x > 184 ? x - 184 : 184 - x;
        return away <= half && (away >= half - 76 || (y > 236 && y < 300));
    }
    return 0;
}

/* A ring above and one below that meet in the middle, each without the part where the other goes on. */
static int in_s(int x, int y) {
    return (in_ring(x, y, 138, 113, 113, 43) && (x < 138 || y < 90)) || (in_ring(x, y, 138, 271, 113, 43) && (x >= 138 || y > 294));
}

static int in_name(int x, int y) {
    return in_letter('A', x, y) || in_letter('O', x - 390, y) || in_letter('O', x - 960, y) || in_s(x - 1370, y);
}

static uint32_t blend(uint32_t a, uint32_t b, int part, int of) {
    uint32_t out = 0;
    for (int s = 0; s < 24; s += 8) out |= (uint32_t)(((int)(a >> s & 255) * (of - part) + (int)(b >> s & 255) * part) / of) << s;
    return out;
}

static void draw_start_picture(int x, int y) {
    static uint32_t pixels[START_W * START_TALL];
    static int made = -1;
    if (made != ui_dark) {                                  /* only once for each set of colors */
        int left = (START_W * 4 - 1646) / 2;
        for (int j = 0; j < START_TALL; j++)
            for (int i = 0; i < START_W; i++) {
                int name = 0, edge = 0, inside = 0;
                for (int k = 0; k < 16; k++) {
                    int px = i * 4 + k % 4, py = j * 4 + k / 4;
                    if (j < 110) name += in_name(px - left, py - 32);
                    else if (j >= FIELD_Y - 1) {
                        edge += in_round(px, py, 0, FIELD_Y * 4, START_W * 4 - 1, (FIELD_Y + FIELD_H) * 4 - 1, FIELD_H * 2);
                        inside += in_round(px, py, 6, FIELD_Y * 4 + 6, START_W * 4 - 7, (FIELD_Y + FIELD_H) * 4 - 7, FIELD_H * 2 - 6);
                    }
                }
                uint32_t c = blend(UI_PAPER, blend(0x4AA8F0, 0xF0609C, i * 4 > left ? i * 4 - left : 0, 1646 > i * 4 - left ? 1646 : i * 4 - left), name, 16);
                pixels[j * START_W + i] = blend(blend(c, UI_SHADOW, edge, 16), UI_PAPER, inside, 16);
            }
        made = ui_dark;
    }
    ao_blit(x, y, START_W, START_TALL, pixels);
}

static void draw_spot(int x, int y, uint32_t color, uint32_t back) {
    static uint32_t pixels[SPOT * SPOT];
    for (int i = 0; i < SPOT * SPOT; i++) {
        int in = 0;
        for (int k = 0; k < 16; k++) in += in_disc(i % SPOT * 4 + k % 4, i / SPOT * 4 + k / 4, SPOT * 2, SPOT * 2, SPOT * 2 - 2);
        pixels[i] = blend(back, color, in, 16);
    }
    ao_blit(x, y, SPOT, SPOT, pixels);
}

static int start_x, start_y;            /* the picture's corner */

/* Is there room for it in this part of the window? */
static int start_fits(int w, int h) { return w >= START_W + 16 && h >= START_TALL + 150; }

static int spot_x(int i) { return start_x + (START_W - SHORTCUTS * SPOT_W) / 2 + i * SPOT_W; }
static int spot_y(void) { return start_y + START_TALL + 24; }

/* text: what is typed. at: the shortcut that Tab chose, or -1. */
static void draw_start(int x, int y, int w, int h, const char* text, int at) {
    int n = (int)ao_strlen(text), room = (START_W - 56) / 8, k = 0;
    char line[80];
    start_x = x + (w - START_W) / 2;
    start_y = y + (h - START_TALL - 130) * 2 / 5;
    ao_fill_rect(x, y, w, h, UI_PAPER);
    draw_start_picture(start_x, start_y);
    for (int i = n > room - 1 ? n - room + 1 : 0; text[i]; i++) line[k++] = text[i];
    line[k++] = '_';
    line[k] = '\0';
    ui_text(start_x + 28, start_y + FIELD_Y + 16, n ? line : "Search, or type an address", room, n ? UI_TEXT : UI_COLOR(0x7A8296, 0x9AA1B5), UI_PAPER);
    for (int i = 0; i < SHORTCUTS; i++) {
        int sx = spot_x(i), sy = spot_y();
        if (i == at) ao_fill_rect(sx + 2, sy - 8, SPOT_W - 4, 96, UI_SELECT);
        uint32_t back = i == at ? UI_SELECT : UI_PAPER;
        draw_spot(sx + (SPOT_W - SPOT) / 2, sy, shortcuts[i].color, back);
        ao_draw_text(sx + SPOT_W / 2 - 4, sy + 16, shortcuts[i].letter, 0xFFFFFF, shortcuts[i].color);
        ao_draw_text(sx + (SPOT_W - 8 * (int)ao_strlen(shortcuts[i].name)) / 2, sy + 60, shortcuts[i].name, i == at ? UI_SELECT_TEXT : UI_TEXT, back);
    }
}

/* The shortcut that was clicked, or -1. */
static int start_clicked(const ui_event_t* e) {
    for (int i = 0; i < SHORTCUTS; i++) if (ui_hit(e, spot_x(i) + 2, spot_y() - 8, SPOT_W - 4, 96)) return i;
    return -1;
}

#endif
