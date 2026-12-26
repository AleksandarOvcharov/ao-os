/* The page in lines, and what is drawn. */
#include "browser.h"

#define PAD 6
#define LINES 65536

page_t page;
int top, nlines, chosen, cursor, field_at = -1;
char field[URL_MAX], status[URL_MAX];
ui_button_t buttons[3];
static int lines[LINES + 1];            /* where each line starts in the text */

control_t* control_of(int link) { return link && page.link_href[link] < 0 ? &page.controls[-1 - page.link_href[link]] : 0; }
int is_text(const control_t* c) { return c && (c->type == C_TEXT || c->type == C_PASSWORD); }

int rows(void) { int n = (ui_h - TOP - BOTTOM - 2 * PAD) / 16; return n > 0 ? n : 1; }
static int cols(void) { int n = (ui_w - 2 * PAD - UI_BAR) / 8; return n > 250 ? 250 : (n > 12 ? n : 12); }
static int indent_of(int line) { return lines[line] < page.size ? (page.attr[lines[line]] >> A_INDENT) * 2 : 0; }

int line_of(int place) {
    int low = 0, high = nlines - 1;
    while (low < high) {
        int middle = (low + high + 1) / 2;
        if (lines[middle] <= place) low = middle; else high = middle - 1;
    }
    return low;
}

void scroll_to(int line) {
    if (line > nlines - rows()) line = nlines - rows();
    top = line > 0 ? line : 0;
}

/* Breaks the text into lines, between words where it can. */
void layout(int keep_place) {
    int place = keep_place && nlines ? lines[top] : 0;
    nlines = 0;
    for (int i = 0; i < page.size && nlines < LINES; ) {
        lines[nlines] = i;
        int end = i + cols() - indent_of(nlines++), j = i;
        while (j < page.size && j < end && page.text[j] != '\n') j++;
        if (j < page.size && page.text[j] != '\n' && page.text[j] != ' ') {
            int word = j;
            while (word > i && page.text[word - 1] != ' ') word--;
            if (word > i) j = word;
        }
        i = j < page.size && (page.text[j] == '\n' || page.text[j] == ' ') ? j + 1 : j;
    }
    lines[nlines] = page.size;
    scroll_to(line_of(place));
}

/* ── Links and fields ───────────────────────────────────────────────────── */

/* Makes a link or a control the one that keys are for. */
void take(int link) {
    control_t* c = control_of(link);
    chosen = link;
    if (is_text(c)) { cursor = (int)ao_strlen(page.hrefs + c->typed); control_show(&page, c, cursor); }
    int n = 0;
    for (const char* p = page.hrefs + (c ? c->hint : page.link_href[link]); *p && n < URL_MAX - 1; ) status[n++] = *p++;
    status[n] = '\0';
}

/* The next link, or the one before: from the chosen one if it is seen, else from the top. */
void choose(int step) {
    int seen = chosen && page.link_at[chosen] >= lines[top] && line_of(page.link_at[chosen]) < top + rows(), next = chosen;
    if (!page.nlinks) return;
    if (!seen) {
        for (next = 1; next <= page.nlinks && page.link_at[next] < lines[top]; next++) {}
        if (step < 0) next--;
    } else next += step;
    while (next >= 1 && next <= page.nlinks && page.link_at[next] == page.size) next += step;
    if (next < 1 || next > page.nlinks) return;
    take(next);
    int line = line_of(page.link_at[chosen]);
    if (line < top) scroll_to(line);
    if (line >= top + rows()) scroll_to(line - rows() + 1);
}

int link_at(int x, int y) {
    int line = top + (y - TOP - PAD) / 16, col = (x - PAD) / 8;
    if (y < TOP + PAD || line >= nlines || line >= top + rows() || x < PAD) return 0;
    int place = lines[line] + col - indent_of(line);
    return place >= lines[line] && place < lines[line + 1] ? page.attr[place] & A_LINK : 0;
}

/* ── Drawing ────────────────────────────────────────────────────────────── */

void draw_status(void) {
    ao_fill_rect(0, ui_h - BOTTOM, ui_w, BOTTOM, UI_FACE);
    ui_text(PAD, ui_h - BOTTOM + 2, status, (ui_w - 2 * PAD) / 8, UI_TEXT, UI_FACE);
}

static void draw_line(int n, int y) {
    int width = cols() * 8, x = PAD, i = lines[n], end = lines[n + 1];
    while (end > i && page.text[end - 1] == '\n') end--;
    ao_fill_rect(x, y, indent_of(n) * 8, 16, UI_PAPER);
    x += indent_of(n) * 8;
    while (i < end) {
        char run[255 * 3 + 1];
        uint16_t attr = page.attr[i];
        int k = 0, size = 0, link = attr & A_LINK, on = link && link == chosen;
        while (i < end && k < 255 && page.attr[i] == attr) { size += utf8_put(page.text[i++], run + size); k++; }
        run[size] = '\0';
        uint32_t color = on ? UI_SELECT_TEXT : link ? 0x0000E0 : attr & A_HEADING ? 0x800000 : attr & A_BOLD ? UI_TEXT : 0x404040;
        const control_t* c = control_of(link);
        if (is_text(c)) {
            int first = i - k - page.link_at[link], at = utf8_count(page.hrefs + c->typed, cursor), col = (at < c->width ? at : c->width - 1) - first;
            ui_text(x, y, run, k, UI_TEXT, on ? 0xFFFFA0 : 0xE8E8E8);
            if (on && col >= 0 && col < k) ao_fill_rect(x + col * 8, y, 2, 16, UI_TEXT);
        }
        else ui_text(x, y, run, k, c && !on ? UI_TEXT : color, on ? UI_SELECT : c ? UI_FACE : UI_PAPER);
        if (link) ao_fill_rect(x, y + 15, k * 8, 1, c ? UI_SHADOW : color);
        x += k * 8;
    }
    if (x < PAD + width) ao_fill_rect(x, y, PAD + width - x, 16, UI_PAPER);
}

void draw(void) {
    int from = buttons[2].x + buttons[2].w + 6, room = rows() * 16, bar = ui_w - UI_BAR, area = ui_h - TOP - BOTTOM;
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    for (int i = 0; i < 3; i++) ui_draw_button(&buttons[i]);
    ui_draw_field(from, 7, ui_w - from - 6, field, field_at);
    ao_fill_rect(0, TOP, bar, PAD, UI_PAPER);
    ao_fill_rect(0, TOP + PAD + room, bar, area - PAD - room, UI_PAPER);
    ao_fill_rect(0, TOP, PAD, area, UI_PAPER);
    ao_fill_rect(PAD + cols() * 8, TOP, bar - PAD - cols() * 8, area, UI_PAPER);
    for (int i = 0; i < rows(); i++) {
        if (top + i < nlines) draw_line(top + i, TOP + PAD + i * 16);
        else ao_fill_rect(PAD, TOP + PAD + i * 16, cols() * 8, 16, UI_PAPER);
    }
    ao_fill_rect(bar, TOP, UI_BAR, area, UI_FACE);
    ui_draw_thumb(bar, TOP, area, top, rows(), nlines);
    draw_status();
}
