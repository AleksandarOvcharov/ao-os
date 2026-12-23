/* browser.aob [address]: web pages as text with links, over http and https.
 * Click a link, or Tab and Enter. In a form: type, Enter sends it; the space bar ticks and chooses.
 * Backspace: back. Ctrl+L: the address. Ctrl+R: again. Esc: stop. */
#include "aoui.h"
#include "browser/browser.h"

#define TOP 36                          /* the buttons and the address */
#define BOTTOM 20                       /* what goes on */
#define PAD 6
#define LINES 65536
#define HISTORY 16

static page_t page;
static char raw[RAW_MAX];
static int raw_size;                    /* -1: what is shown did not come from a server */
static int is_html, whole;
static char url[URL_MAX];               /* of the page that is shown */
static struct { char url[URL_MAX]; int top; } past[HISTORY];
static int npast;

static int lines[LINES + 1], nlines, top;       /* where each line starts in the text */
static char field[URL_MAX];             /* the address as it is typed */
static int at = -1;                     /* the cursor in it; -1: the keys are for the page */
static int chosen;                      /* the link for Enter, 0: none */
static int cursor;                      /* in the chosen text field */
static char status[URL_MAX];
static char sent[DATA_MAX];             /* the form that the page is the answer to */
static int posted;
static ui_button_t buttons[2];

static control_t* control_of(int link) { return link && page.link_href[link] < 0 ? &page.controls[-1 - page.link_href[link]] : 0; }
static int is_text(const control_t* c) { return c && (c->type == C_TEXT || c->type == C_PASSWORD); }

static int rows(void) { int n = (ui_h - TOP - BOTTOM - 2 * PAD) / 16; return n > 0 ? n : 1; }
static int cols(void) { int n = (ui_w - 2 * PAD - UI_BAR) / 8; return n > 250 ? 250 : (n > 12 ? n : 12); }
static int indent_of(int line) { return lines[line] < page.size ? (page.attr[lines[line]] >> A_INDENT) * 2 : 0; }

/* Breaks the text into lines, between words where it can. */
static void layout(void) {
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
}

static int line_of(int place) {
    int low = 0, high = nlines - 1;
    while (low < high) {
        int middle = (low + high + 1) / 2;
        if (lines[middle] <= place) low = middle; else high = middle - 1;
    }
    return low;
}

static void scroll_to(int line) {
    if (line > nlines - rows()) line = nlines - rows();
    top = line > 0 ? line : 0;
}

/* ── Drawing ────────────────────────────────────────────────────────────── */

static void draw_status(void) {
    ao_fill_rect(0, ui_h - BOTTOM, ui_w, BOTTOM, UI_FACE);
    ui_text(PAD, ui_h - BOTTOM + 2, status, (ui_w - 2 * PAD) / 8, UI_TEXT, UI_FACE);
}

static void draw_line(int n, int y) {
    int width = cols() * 8, x = PAD, i = lines[n], end = lines[n + 1];
    while (end > i && page.text[end - 1] == '\n') end--;
    ao_fill_rect(x, y, indent_of(n) * 8, 16, UI_PAPER);
    x += indent_of(n) * 8;
    while (i < end) {
        char run[256];
        uint16_t attr = page.attr[i];
        int k = 0, link = attr & A_LINK, on = link && link == chosen;
        while (i < end && k < 255 && page.attr[i] == attr) run[k++] = page.text[i++];
        run[k] = '\0';
        uint32_t color = on ? UI_SELECT_TEXT : link ? 0x0000E0 : attr & A_HEADING ? 0x800000 : attr & A_BOLD ? UI_TEXT : 0x404040;
        const control_t* c = control_of(link);
        if (is_text(c)) {
            int first = i - k - page.link_at[link], col = (cursor < c->width ? cursor : c->width - 1) - first;
            ui_text(x, y, run, k, UI_TEXT, on ? 0xFFFFA0 : 0xE8E8E8);
            if (on && col >= 0 && col < k) ao_fill_rect(x + col * 8, y, 2, 16, UI_TEXT);
        }
        else ui_text(x, y, run, k, c && !on ? UI_TEXT : color, on ? UI_SELECT : c ? UI_FACE : UI_PAPER);
        if (link) ao_fill_rect(x, y + 15, k * 8, 1, c ? UI_SHADOW : color);
        x += k * 8;
    }
    if (x < PAD + width) ao_fill_rect(x, y, PAD + width - x, 16, UI_PAPER);
}

static void draw(void) {
    int from = buttons[1].x + buttons[1].w + 6, room = rows() * 16, bar = ui_w - UI_BAR, area = ui_h - TOP - BOTTOM;
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    for (int i = 0; i < 2; i++) ui_draw_button(&buttons[i]);
    ui_draw_field(from, 7, ui_w - from - 6, field, at);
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

/* ── Pages ──────────────────────────────────────────────────────────────── */

static int progress(int bytes) {
    static int shown;
    if (ui_closing) return 1;
    int key = ao_getkey(), now = ao_uptime();
    if (bytes && now - shown < 20) return key == 27;
    shown = now;
    char number[12];
    ao_itoa(bytes / 1024, number);
    ao_strcpy(status, "Loading... ");
    ao_strcpy(status + 11, number);
    ao_strcpy(status + ao_strlen(status), " KB (Esc stops)");
    draw_status();
    return key == 27;
}

static int begins(const char* s, const char* with) {
    while (*with) if (*s++ != *with++) return 0;
    return 1;
}

/* Shows what is in raw. */
static void show(const char* target) {
    if (is_html) html_read(&page, raw, raw_size, target);
    else text_read(&page, raw, raw_size);
    layout();
    chosen = 0;
    scroll_to(page.target >= 0 ? line_of(page.target) : 0);
    ao_window_title(page.title[0] ? page.title : "Browser");
    ao_strcpy(status, whole ? "" : "The page is not complete.");
}

static void show_message(const char* title, const char* text) {
    text_read(&page, text, (int)ao_strlen(text));
    raw_size = -1;
    layout();
    chosen = top = 0;
    ao_window_title(title);
    status[0] = '\0';
}

static const char* fragment(const char* s) {
    while (*s && *s != '#') s++;
    return *s ? s + 1 : "";
}

/* The page at to, which is a whole address. data: a form to send there, or 0. */
static void load(const char* to, const char* target, const char* data) {
    reply_t reply = { "", 0, 0 };
    const char* why = 0;
    if (to != url) ao_strcpy(url, to);
    ao_strcpy(field, url);
    at = -1;
    ao_strcpy(status, "Connecting...");
    draw();
    raw_size = fetch(url, &data, raw, &reply, progress, &why);
    posted = data != 0;
    ao_strcpy(field, url);
    if (raw_size < 0) { show_message("Not found", why); return; }
    is_html = !reply.type[0] || begins(reply.type, "text/html") || begins(reply.type, "application/xhtml");
    whole = reply.whole;
    if (!is_html && !begins(reply.type, "text/") && !begins(reply.type, "application/json")) {
        show_message("Browser", "This is not a page but a file. In the terminal, wget saves it:\n\nwget address name");
        return;
    }
    if (!raw_size) { show_message("Browser", reply.status >= 400 ? "The server does not have this page." : "The page is empty."); return; }
    show(target);
}

static void remember(void) {
    if (!url[0]) return;
    if (npast == HISTORY) { for (int i = 1; i < HISTORY; i++) past[i - 1] = past[i]; npast--; }
    ao_strcpy(past[npast].url, url);
    past[npast++].top = top;
}

static void back(void) {
    if (!npast) return;
    int line = past[--npast].top;
    if (raw_size < 0 || posted || ao_strcmp(past[npast].url, url) != 0) load(past[npast].url, "", 0);
    else chosen = 0;
    if (raw_size >= 0) scroll_to(line);
}

/* What addresses in the page start from. */
static const char* base(void) {
    static char from[URL_MAX];
    return page.base[0] && url_join(url, page.base, from) == 0 ? from : url;
}

static void send_form(int form, const control_t* pressed) {
    static char to[URL_MAX], data[DATA_MAX];
    const form_t* f = &page.forms[form];
    const char* action = page.hrefs + f->action;
    if (f->files) { ao_strcpy(status, "Forms that send files are not supported."); return; }
    int n = form_data(&page, form, pressed, data, DATA_MAX), at = 0;
    if (url_join(action[0] ? base() : url, action, to) != 0) { ao_strcpy(status, "The form does not go to a web address."); return; }
    if (!f->post) {                                     /* it becomes the address's question */
        while (to[at] && to[at] != '?') at++;
        if (n >= 0 && at + n + 2 > URL_MAX) n = -1;
        if (n >= 0) { to[at] = '?'; ao_strcpy(to + at + 1, data); }
    }
    if (n < 0) { ao_strcpy(status, "This is too much to send."); return; }
    if (begins(url, "https:") && !begins(to, "https:") && ui_message("This form is sent without encryption:\nothers can read it on the way. Send it?", "No|Yes") != 1) return;
    remember();
    if (f->post) ao_strcpy(sent, data);
    load(to, "", f->post ? sent : 0);
}

static void follow(int link) {
    static char to[URL_MAX];
    const char* href = page.hrefs + page.link_href[link];
    static char target[64];
    int n = 0;
    for (const char* p = fragment(href); *p && n < 63; ) target[n++] = *p++;        /* the page's text goes away before it is needed */
    target[n] = '\0';
    if (url_join(href[0] == '#' ? url : base(), href, to) != 0) { ao_strcpy(status, "This link is not a web address."); return; }
    remember();
    if (raw_size >= 0 && target[0] && ao_strcmp(to, url) == 0) show(target);
    else load(to, target, 0);
}

/* Makes a link or a control the one that keys are for. */
static void take(int link) {
    control_t* c = control_of(link);
    chosen = link;
    if (is_text(c)) { cursor = (int)ao_strlen(page.hrefs + c->typed); control_show(&page, c, cursor); }
    int n = 0;
    for (const char* p = page.hrefs + (c ? c->hint : page.link_href[link]); *p && n < URL_MAX - 1; ) status[n++] = *p++;
    status[n] = '\0';
}

/* Enter or a click. */
static void activate(int link) {
    control_t* c = control_of(link);
    if (!c) { follow(link); return; }
    take(link);
    if (c->type == C_SUBMIT) send_form(c->form, c);
    else control_press(&page, c, 0);
}

/* The address as somebody types it: without a scheme it is https. */
static void go(void) {
    static char typed[URL_MAX * 3 + 9], to[URL_MAX];
    int n = 0, has = 0;
    for (const char* p = field; *p && *p != '/'; p++) has |= p[0] == ':' && p[1] == '/' && p[2] == '/';
    if (!field[0]) return;
    if (!has) { ao_strcpy(typed, "https://"); n = 8; }
    n += cp1251_to_utf8(field, (int)ao_strlen(field), typed + n);
    typed[n] = '\0';
    if (url_join("", typed, to) != 0) { ao_strcpy(status, "This is not a web address."); return; }
    remember();
    load(to, fragment(typed), 0);
}

/* The next link, or the one before: from the chosen one if it is seen, else from the top. */
static void choose(int step) {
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

static int link_at(int x, int y) {
    int line = top + (y - TOP - PAD) / 16, col = (x - PAD) / 8;
    if (y < TOP + PAD || line >= nlines || line >= top + rows() || x < PAD) return 0;
    int place = lines[line] + col - indent_of(line);
    return place >= lines[line] && place < lines[line + 1] ? page.attr[place] & A_LINK : 0;
}

static void page_key(int key) {
    control_t* c = control_of(chosen);
    int scrolls = key == AO_KEY_UP || key == AO_KEY_DOWN || key == AO_KEY_PAGEUP || key == AO_KEY_PAGEDOWN;
    if (key == '\t') choose(1);
    else if (key == 27) chosen = 0;
    else if (is_text(c) && !scrolls) {
        if (key == '\n') { send_form(c->form, 0); return; }
        ui_field_key(page.hrefs + c->typed, &cursor, c->room, key);
        if (cp1251_is_text(key) || key == '\b' || key == AO_KEY_DELETE || key == UI_CTRL('v')) c->edited = 1;
        control_show(&page, c, cursor);
    }
    else if (key == '\n' && chosen) activate(chosen);
    else if (c && key == ' ') activate(chosen);
    else if (c && c->type == C_SELECT && cp1251_is_text(key)) control_press(&page, c, key);
    else if (key == '\b') back();
    else if (key == AO_KEY_UP) scroll_to(top - 1);
    else if (key == AO_KEY_DOWN) scroll_to(top + 1);
    else if (key == AO_KEY_PAGEUP) scroll_to(top - rows() + 1);
    else if (key == AO_KEY_PAGEDOWN || key == ' ') scroll_to(top + rows() - 1);
    else if (key == AO_KEY_HOME) scroll_to(0);
    else if (key == AO_KEY_END) scroll_to(nlines);
    else if (key == AO_KEY_LEFT) choose(-1);
    else if (key == AO_KEY_RIGHT) choose(1);
}

void _start(void) {
    static char labels[] = "Back|Again";
    if (ui_open("Browser", 720, 520, draw) != 0) ao_exit(1);
    ui_row(buttons, 2, 6, 6, labels);
    show_message("Browser", "Type an address above and press Enter.\n\n"
        "Tab         the next link or field, Enter opens or sends it\nBackspace   back\nCtrl+L      the address\nCtrl+R      load the page again\n\n"
        "Pages are shown as text: without pictures, scripts or cookies.");
    if (ao_argc() > 1 && ao_strlen(ao_argv(1)) < URL_MAX) { ao_strcpy(field, ao_argv(1)); go(); }
    else at = 0;

    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (e.type == UI_RESIZE) {
            int place = nlines ? lines[top] : 0;
            layout();
            scroll_to(line_of(place));
        }
        int key = e.type == UI_KEY ? e.key : 0, from = buttons[1].x + buttons[1].w + 6;
        if (ui_clicked(&e, &buttons[0])) back();
        else if (ui_clicked(&e, &buttons[1]) || key == UI_CTRL('r')) { if (url[0] && (!posted || ui_message("Send the form again?", "Yes|No") == 0)) load(url, "", posted ? sent : 0); }
        else if (key == UI_CTRL('l') || ui_hit(&e, from, 7, ui_w - from - 6, 22)) {
            if (at < 0) { field[0] = '\0'; at = 0; }        /* a new one; Esc gives the old one back */
            else if (e.type == UI_MOUSE) at = (int)ao_strlen(field);
        }
        else if (key && at >= 0) {
            if (key == '\n') go();
            else if (key == 27) { ao_strcpy(field, url); at = -1; }
            else ui_field_key(field, &at, sizeof field, key);
        }
        else if (key) page_key(key);
        else if (ui_hit(&e, ui_w - UI_BAR, TOP, UI_BAR, ui_h - TOP - BOTTOM))
            scroll_to((int)((long)nlines * (e.mouse.y - TOP) / (ui_h - TOP - BOTTOM)) - rows() / 2);
        else if (ui_hit(&e, 0, TOP, ui_w, ui_h - TOP - BOTTOM)) {
            int link = link_at(e.mouse.x, e.mouse.y);
            if (at >= 0 && url[0]) ao_strcpy(field, url);
            if (url[0] || link) at = -1;
            if (link) activate(link); else chosen = 0;
        }
        else if (e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_WHEEL) scroll_to(top + 3 * e.mouse.button);
    }
    ao_exit(0);
}
