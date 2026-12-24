/* browser.aob [address]: a web browser. Pages are shown as text with links and forms (html.h);
 * no pictures, styles or scripts. http, https and files (file:/page.html). */
#include "aoui.h"
#include "html.h"

#define BODY_MAX (1024 * 1024)
#define HEAD_MAX 16384
#define TOP      32                     /* the buttons and the address */
#define FOOT     20
#define ROW      18
#define HISTORY  32

#define C_LINK   UI_COLOR(0x1A5FD0, 0x7CB0FF)
#define C_HEAD   UI_COLOR(0x1F3A70, 0xB4CCFF)
#define C_TRACK  UI_COLOR(0xDDE1EA, 0x2A3042)                 /* behind the scroll bar */
#define C_CODE   UI_COLOR(0x2B6E3F, 0x8CD8A0)

static const char home_page[] =
    "<title>Start</title><h1>AO OS Browser</h1>"
    "<p>Type an address above, or words to search for."
    "<form action='https://frogfind.com/'><input name=q> <input type=submit value=Search></form>"
    "<ul><li><a href='https://example.com/'>example.com</a>"
    "<li><a href='https://en.wikipedia.org/wiki/Operating_system'>Wikipedia: Operating system</a>"
    "<li><a href='https://bg.wikipedia.org/'>Wikipedia in Bulgarian</a>"
    "<li><a href='https://news.ycombinator.com/'>Hacker News</a>"
    "<li><a href='https://github.com/AleksandarOvcharov/ao-os'>AO OS on GitHub</a></ul>"
    "<h2>Keys</h2><pre>Tab, Enter     next link, open it\n"
    "Backspace      back\n"
    "Ctrl+L         address\n"
    "Ctrl+C, Ctrl+V copy the address of the link or page, open a copied one\n"
    "Ctrl+R         load again\n"
    "Ctrl+S         save the page to the disk\n"
    "Esc            stop loading\n"
    "Arrows, Page Up, Page Down, Space: scroll</pre>";

static page_t page;
static char* body;
static int body_len, is_html, cp1251, cut;
static int top, chosen = -1;            /* the first row seen; the span Tab stopped at */
static char url[URL_MAX];               /* of the page that is shown */
static char address[URL_MAX];           /* what is in the address field */
static int typing;
static char status[128];

static struct { char url[URL_MAX]; int top; } history[HISTORY];
static int visited;

static ui_button_t buttons[3];

/* ── Drawing ────────────────────────────────────────────────────────────── */

static int columns(void) { return (ui_w - 16 - UI_BAR) / 8; }
static int rows_seen(void) { int n = (ui_h - TOP - FOOT - 4) / ROW; return n > 0 ? n : 1; }

static void clamp(void) {
    if (top > page.rows - rows_seen()) top = page.rows - rows_seen();
    if (top < 0) top = 0;
}

static void draw_address(void) {
    int x = buttons[2].x + buttons[2].w + 8, room = (ui_w - x - 14) / 8;
    char line[256];
    int n = h_len(address), from = typing && n > room - 1 ? n - room + 1 : 0, k = 0;
    ui_box(x, 4, ui_w - x - 6, 24, 1);
    while (address[from] && k < 254) line[k++] = address[from++];
    if (typing) line[k++] = '_';
    line[k] = '\0';
    ui_text(x + 4, 8, line, room, UI_TEXT, UI_PAPER);
}

static void draw_status(void) {
    ao_fill_rect(0, ui_h - FOOT, ui_w, 1, UI_SHADOW);
    ao_fill_rect(0, ui_h - FOOT + 1, ui_w, FOOT - 1, UI_FACE);
    ui_text(6, ui_h - FOOT + 3, status, (ui_w - 12) / 8, UI_TEXT, UI_FACE);
}

static void say(const char* s) {
    status[0] = '\0';
    h_add(status, sizeof status, s);
    draw_status();
}

/* The first span of a row, or of the next one that has any. */
static int span_at(int row) {
    int low = 0, high = page.span_count;
    while (low < high) {
        int mid = (low + high) / 2;
        if (page.spans[mid].row < row) low = mid + 1; else high = mid;
    }
    return low;
}

static void draw_span(int i) {
    const span_t* s = &page.spans[i];
    int x = 8 + s->col * 8, y = TOP + 2 + (s->row - top) * ROW, w = s->len * 8;
    int on = chosen >= 0 && s->link != -1 && s->link == page.spans[chosen].link;
    if (s->style & S_RULE) { ao_fill_rect(x, y + 8, w, 1, UI_SHADOW); return; }
    uint32_t fg = s->link <= -2 ? UI_TEXT : s->link >= 0 ? C_LINK : s->style & S_HEAD ? C_HEAD : s->style & S_CODE ? C_CODE : UI_TEXT;
    uint32_t bg = s->link <= -2 ? UI_FACE : UI_PAPER;
    if (on) { fg = UI_SELECT_TEXT; bg = UI_SELECT; }
    char line[256];
    for (int at = 0; at < s->len; at += 255) {
        int n = s->len - at < 255 ? s->len - at : 255;
        for (int k = 0; k < n; k++) line[k] = page.text[s->text + at + k];
        line[n] = '\0';
        ao_draw_text(x + at * 8, y, line, fg, bg);
    }
    if (s->link >= 0 || s->style & (S_HEAD | S_BOLD)) ao_fill_rect(x, y + 15, w, 1, s->link >= 0 ? fg : s->style & S_HEAD ? C_HEAD : UI_SHADOW);
}

static void draw_page(void) {
    int seen = rows_seen(), height = ui_h - TOP - FOOT;
    ao_fill_rect(0, TOP, ui_w - UI_BAR, height, UI_PAPER);
    for (int i = span_at(top); i < page.span_count && page.spans[i].row < top + seen; i++) draw_span(i);
    ao_fill_rect(ui_w - UI_BAR, TOP, UI_BAR, height, C_TRACK);
    if (page.rows > seen) {
        int size = height * seen / page.rows;
        if (size < 16) size = 16;
        ui_box(ui_w - UI_BAR, TOP + (int)((long)(height - size) * top / (page.rows - seen)), UI_BAR, size, 0);
    }
}

static void draw(void) {
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    for (int i = 0; i < 3; i++) ui_draw_button(&buttons[i]);
    draw_address();
    draw_page();
    draw_status();
}

/* ── Loading ────────────────────────────────────────────────────────────── */

static void lay_out(int again) {
    html_layout(&page, body, body_len, columns(), is_html, cp1251, again);
    chosen = -1;
    clamp();
}

static void show_text(const char* html) {
    for (body_len = 0; html[body_len]; body_len++) body[body_len] = html[body_len];
    is_html = 1;
    cp1251 = cut = 0;
}

static int find(const char* text, int len, const char* word) {
    for (int i = 0; i < len; i++) if (h_starts(text + i, text + len, word)) return i;
    return -1;
}

/* The value of a header. 1 if it is there. */
static int header(const char* head, const char* name, char* out, int max) {
    out[0] = '\0';
    for (const char* p = head; *p; ) {
        const char* end = p;
        while (*end && *end != '\n') end++;
        if (h_starts(p, end, name) && p[h_len(name)] == ':') {
            int n = 0;
            for (p += h_len(name) + 1; p < end && h_space(*p); p++) { }
            for (; p < end && *p != '\r' && n < max - 1; p++) out[n++] = *p;
            out[n] = '\0';
            return 1;
        }
        p = *end ? end + 1 : end;
    }
    return 0;
}

static int number(const char* s, int base) {
    long v = 0;
    for (; *s && v < 0x7FFFFFF; s++) {
        int c = h_lower(*s), d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
        if (d >= base) break;
        v = v * base + d;
    }
    return (int)v;
}

/* Bytes from the server, one piece at a time. */
static char piece[8192];
static int sock, piece_len, piece_at;
static const char* trouble;             /* why it failed, or 0 */

static int next_byte(void) {            /* or -1: the end, or trouble */
    if (piece_at == piece_len) {
        for (int key; (key = ao_getkey()); ) if (key == 27) trouble = "Stopped.";
        if (trouble || ui_closing) return -1;
        piece_at = 0;
        for (int waits = 0; waits < 3 && !ui_closing; waits++)      /* 10 seconds each */
            if ((piece_len = ao_recv(sock, piece, sizeof piece)) != AO_NET_TIMEOUT) break;
        if (piece_len <= 0) {
            if (piece_len < 0) trouble = piece_len == AO_NET_TIMEOUT ? "The server does not answer." : "The connection broke.";
            piece_len = 0;
            return -1;
        }
    }
    return (unsigned char)piece[piece_at++];
}

/* Up to count bytes (-1: until the end) into body. 1 if all came and there is room for more. */
static int take(int count) {
    while (count) {
        if (body_len == BODY_MAX) { cut = 1; return 0; }
        int c = next_byte();
        if (c < 0) return count < 0 && !trouble;
        body[body_len++] = (char)c;
        if (count > 0) count--;
        if (body_len % 32768 == 0) {
            char line[48] = "Loading... ", n[12];
            ao_itoa(body_len / 1024, n);
            h_add(line, sizeof line, n);
            h_add(line, sizeof line, " KB (Esc stops)");
            say(line);
        }
    }
    return 1;
}

static void take_chunks(void) {
    for (;;) {
        char size[16];
        int n = 0, c;
        while ((c = next_byte()) >= 0 && c != '\n') if (n < 15 && c != '\r') size[n++] = (char)c;
        size[n] = '\0';
        if (c < 0 || !number(size, 16)) return;
        if (!take(number(size, 16))) return;
        while ((c = next_byte()) >= 0 && c != '\n') { }
    }
}

static char head[HEAD_MAX];

/* One request. The answer's number with head and body filled, or -1 and trouble. */
static int request(const char* where) {
    url_t u;
    static char ask[URL_MAX + 512];
    char value[32], port[12];
    trouble = 0;
    if (url_parse(where, &u) != 0) { trouble = "This is not an address."; return -1; }
    char line[160] = "Connecting to ";
    h_add(line, sizeof line, u.host);
    h_add(line, sizeof line, "...");
    say(line);
    if (u.https) {
        sock = ao_tls_connect(u.host, (uint16_t)u.port);
        if (sock < 0) {
            static char why[128];
            why[0] = '\0';
            ao_tls_error(why, sizeof why);
            trouble = why[0] ? why : "There is no secure connection to this server.";
            return -1;
        }
    } else {
        uint32_t ip;
        if (ao_resolve(u.host, &ip) != 0) { trouble = "There is no server with this name, or no network."; return -1; }
        sock = ao_connect(ip, (uint16_t)u.port);
        if (sock < 0) { trouble = "The server does not accept connections."; return -1; }
    }
    ask[0] = '\0';
    h_add(ask, sizeof ask, "GET ");
    if (*u.path != '/') h_add(ask, sizeof ask, "/");
    int n = h_len(ask);
    for (const char* p = u.path; *p && *p != '#' && n < URL_MAX + 200; p++) {
        if (*p == ' ') { ask[n++] = '%'; ask[n++] = '2'; ask[n++] = '0'; } else ask[n++] = *p;
    }
    ask[n] = '\0';
    h_add(ask, sizeof ask, " HTTP/1.1\r\nHost: ");
    h_add(ask, sizeof ask, u.host);
    if (u.port != (u.https ? 443 : 80)) { ao_itoa(u.port, port); h_add(ask, sizeof ask, ":"); h_add(ask, sizeof ask, port); }
    h_add(ask, sizeof ask, "\r\nUser-Agent: Mozilla/5.0 (AO OS) Browser/1.0\r\nAccept: text/html, text/*;q=0.8, */*;q=0.1\r\n"
                           "Accept-Encoding: identity\r\nConnection: close\r\n\r\n");
    piece_len = piece_at = body_len = cut = 0;
    if (ao_send(sock, ask, (uint32_t)h_len(ask)) < 0) { trouble = "The connection broke."; ao_sockclose(sock); return -1; }

    int code = 0, c = 0;
    do {                                                    /* 1xx: the real answer follows */
        n = 0;
        while ((c = next_byte()) >= 0) {
            if (n < HEAD_MAX - 1) head[n++] = (char)c;
            if (c == '\n' && ((n >= 2 && head[n - 2] == '\n') || (n >= 4 && head[n - 3] == '\n'))) break;
            if (n == HEAD_MAX - 1) { trouble = "The answer is not a page."; break; }
        }
        head[n] = '\0';
        const char* p = head;
        while (*p && *p != ' ' && *p != '\n') p++;
        code = h_starts(head, head + n, "http/") && *p == ' ' ? number(p + 1, 10) : 0;
    } while (code >= 100 && code < 200 && !trouble && c >= 0);
    if (!trouble && !code) trouble = "The server gave no answer that makes sense.";
    if (!trouble) {
        if (header(head, "transfer-encoding", value, sizeof value) && find(value, h_len(value), "chunked") >= 0) take_chunks();
        else take(header(head, "content-length", value, sizeof value) ? number(value, 10) : -1);
    }
    ao_sockclose(sock);
    if (trouble && body_len && !h_same(trouble, "Stopped.")) trouble = 0;       /* show what came */
    return trouble ? -1 : code;
}

static void save_page(void) {
    char name[64] = "page.htm";
    if (!body_len || !ui_ask("Save as:", name, sizeof name)) return;
    int fd = ao_open(name);
    if (fd >= 0) {
        ao_close(fd);
        if (ui_message("This file exists. Replace it?", "Yes|No") != 0) return;
    }
    say(ao_write_file(name, body, (uint32_t)body_len) == 0 ? "Saved." : "It could not be saved.");
}

static int load_file(const char* name) {
    int fd = ao_open(name), n;
    trouble = 0;
    body_len = cut = 0;
    if (fd < 0) { trouble = "There is no such file."; return -1; }
    while (body_len < BODY_MAX && (n = ao_read(fd, body + body_len, (uint32_t)(BODY_MAX - body_len))) > 0) body_len += n;
    ao_close(fd);
    cp1251 = 0;
    int k = h_len(name);
    is_html = k > 4 && (h_starts(name + k - 4, name + k, ".htm") || h_starts(name + k - 4, name + k, "html"));
    return 0;
}

/* Goes to an address; at: the row to show, or -1 for the part after '#'. */
static void go(const char* to, int at) {
    char now[URL_MAX], next[URL_MAX], type[128];
    now[0] = '\0';
    h_add(now, sizeof now, to);
    typing = 0;
    address[0] = '\0';
    h_add(address, sizeof address, now);
    draw_address();

    int code = 200;
    if (h_starts(now, now + h_len(now), "about:")) { show_text(home_page); trouble = 0; }
    else if (h_starts(now, now + h_len(now), "file:/")) {
        next[0] = '\0';
        h_add(next, sizeof next, now + 5);
        for (char* p = next; *p; p++) if (*p == '#') *p = '\0';
        code = load_file(next);
    } else {
        for (int hops = 0; ; hops++) {
            code = request(now);
            if (code < 301 || code > 308 || (code > 303 && code < 307) || !header(head, "location", type, sizeof type)) break;
            static char location[URL_MAX];
            header(head, "location", location, sizeof location);
            if (hops == 8) { trouble = "The page sends us in circles."; code = -1; break; }
            if (url_join(now, location, next) != 0 || !h_starts(next, next + 4, "http")) { trouble = "The page moved to an address that cannot be opened."; code = -1; break; }
            now[0] = '\0';
            h_add(now, sizeof now, next);
        }
        if (code > 0) {
            header(head, "content-type", type, sizeof type);
            int n = h_len(type), look = body_len < 2048 ? body_len : 2048;
            is_html = !type[0] || find(type, n, "html") >= 0;
            cp1251 = find(type, n, "windows-1251") >= 0 || (find(type, n, "charset") < 0 && find(body, look, "windows-1251") >= 0);
            if (!is_html && !h_starts(type, type + n, "text/") && find(type, n, "json") < 0 && find(type, n, "xml") < 0) {
                draw();
                if (ui_message("This is not a page with text.\nSave it to the disk?", "Yes|No") == 0) {
                    if (cut) ui_message("It is over 1 MB: too big to save.", "OK"); else save_page();
                }
                show_text("<h1>A file</h1><p>It cannot be shown here. Backspace goes back.");
            }
        }
    }
    if (ui_closing) return;
    if (code < 0) {
        show_text("<title>Problem</title><h1>The page cannot be opened</h1><p>");
        for (const char* s = trouble; s && *s; s++) body[body_len++] = *s;
        for (const char* s = "<p>Ctrl+R tries again, Backspace goes back."; *s; s++) body[body_len++] = *s;
    }
    url[0] = address[0] = '\0';
    h_add(url, sizeof url, now);
    h_add(address, sizeof address, now);
    top = at > 0 ? at : 0;
    lay_out(0);
    if (at < 0) for (const char* p = url; *p; p++) if (*p == '#') { int r = anchor_row(&page, p + 1); if (r >= 0) top = r; break; }
    clamp();
    status[0] = '\0';
    if (code >= 400) { ao_itoa(code, status); h_add(status, sizeof status, " from the server. "); }
    if (cut) h_add(status, sizeof status, "Only the first 1 MB is shown. ");
    h_add(status, sizeof status, page.title);
}

/* The page is left for another: remember it. */
static void visit(const char* to) {
    char where[URL_MAX];
    where[0] = '\0';
    h_add(where, sizeof where, to);
    if (url[0]) {
        if (visited == HISTORY) {
            for (int i = 1; i < HISTORY; i++) history[i - 1] = history[i];
            visited--;
        }
        history[visited].url[0] = '\0';
        h_add(history[visited].url, URL_MAX, url);
        history[visited++].top = top;
    }
    go(where, -1);
}

static void back(void) { if (visited) { visited--; go(history[visited].url, history[visited].top); } }

/* What was typed: an address, a file, or words to look for. */
static void open_typed(void) {
    char to[URL_MAX], text[URL_MAX];
    const char* end = address + h_len(address);
    int dot = find(address, h_len(address), "."), space = find(address, h_len(address), " ");
    letters_to_utf8(text, sizeof text, address);
    to[0] = '\0';
    if (!address[0]) { typing = 0; return; }
    if (address[0] == '/') h_add(to, sizeof to, "file:");
    else if (find(address, h_len(address), "://") < 0 && !h_starts(address, end, "about:") && !h_starts(address, end, "file:")) {
        if (space >= 0 || (dot < 0 && find(address, h_len(address), ":") < 0 && !h_starts(address, end, "localhost"))) {
            h_add(to, sizeof to, "https://frogfind.com/?q=");
            if (url_encode(to, sizeof to, text) != 0) return;
            visit(to);
            return;
        }
        h_add(to, sizeof to, "http://");
    }
    if (h_add(to, sizeof to, text) == 0 && url_ascii(to, sizeof to) == 0) visit(to);
}

/* ── Links and fields ───────────────────────────────────────────────────── */

static void submit(int form, int field) {
    char to[URL_MAX];
    if (form >= 0 && page.forms[form].post) { ui_message("This form sends data in a way\n(POST) that is not supported.", "OK"); return; }
    if (form_url(&page, form, field, url, to) != 0) { say("The form cannot be sent."); return; }
    visit(to);
}

static void open_link(int link) {
    char to[URL_MAX];
    if (link <= -2) {
        field_t* f = &page.fields[-2 - link];
        if (f->type == F_SUBMIT) { submit(f->form, -2 - link); return; }
        char text[sizeof f->value], old[sizeof f->value];
        letters_from_utf8(text, sizeof text, f->value);
        ao_strcpy(old, text);
        if (ui_dialog("Text:", "OK|Cancel", text, sizeof text) != 0) return;
        if (!h_same(text, old)) letters_to_utf8(f->value, sizeof f->value, text);
        int others = 0;
        for (int i = 0; i < page.field_count; i++) others += page.fields[i].type == F_TEXT && page.fields[i].form == f->form;
        if (others == 1 && f->form >= 0) { submit(f->form, -1); return; }       /* a search field */
        int row = top;
        lay_out(1);
        top = row;
        clamp();
        return;
    }
    const char* ref = page.strings + page.links[link];
    if (ref[0] == '#') {                            /* a place on this page */
        int r = ref[1] ? anchor_row(&page, ref + 1) : 0;
        if (r >= 0) { top = r; clamp(); }
        return;
    }
    if (url_join(url, ref, to) != 0) { say("This link cannot be opened."); return; }
    visit(to);
}

static void tell_link(int link) {
    status[0] = '\0';
    if (link >= 0) h_add(status, sizeof status, page.strings + page.links[link]);
}

/* The next link after the chosen one, or the first that is seen. */
static void next_link(void) {
    int i = chosen >= 0 && page.spans[chosen].row >= top && page.spans[chosen].row < top + rows_seen() ? chosen : span_at(top) - 1;
    int old = i >= 0 && i == chosen ? page.spans[i].link : -1;
    for (i++; i < page.span_count; i++) if (page.spans[i].link != -1 && page.spans[i].link != old) break;
    if (i >= page.span_count) { chosen = -1; status[0] = '\0'; return; }
    chosen = i;
    if (page.spans[i].row >= top + rows_seen()) top = page.spans[i].row - rows_seen() / 2;
    clamp();
    tell_link(page.spans[i].link);
}

static int link_at(int x, int y) {
    if (y < TOP + 2 || y >= ui_h - FOOT || x < 8 || x >= ui_w - UI_BAR) return -1;
    int row = top + (y - TOP - 2) / ROW, col = (x - 8) / 8;
    for (int i = span_at(row); i < page.span_count && page.spans[i].row == row; i++) {
        const span_t* s = &page.spans[i];
        if (col >= s->col && col < s->col + s->len) return s->link;
    }
    return -1;
}

/* ── Keys and mouse ─────────────────────────────────────────────────────── */

static void type_address(int key) {
    if (key == 27) { typing = 0; address[0] = '\0'; h_add(address, sizeof address, url); }
    else if (key == '\n') open_typed();
    else ui_field_key(address, URL_MAX, key);
}

static void start_typing(void) { typing = 1; address[0] = '\0'; }

/* Of the link that Tab chose, or of the page. */
static void copy_address(void) {
    char to[URL_MAX];
    int link = chosen >= 0 ? page.spans[chosen].link : -1;
    if (link < 0 || url_join(url, page.strings + page.links[link], to) != 0) { to[0] = '\0'; h_add(to, sizeof to, url); }
    ao_clip_set(to, (uint32_t)h_len(to));
    say("The address is copied.");
}

static void key(int k) {
    int page_rows = rows_seen() - 1;
    if (k == UI_CTRL('l')) start_typing();
    else if (k == UI_CTRL('r')) go(url, top);
    else if (k == UI_CTRL('s')) save_page();
    else if (k == UI_CTRL('c')) copy_address();
    else if (k == UI_CTRL('v')) { start_typing(); type_address(k); }
    else if (k == '\b') back();
    else if (k == '\t') next_link();
    else if (k == '\n') { if (chosen >= 0) open_link(page.spans[chosen].link); }
    else if (k == AO_KEY_UP) top--;
    else if (k == AO_KEY_DOWN) top++;
    else if (k == AO_KEY_PAGEUP) top -= page_rows;
    else if (k == AO_KEY_PAGEDOWN || k == ' ') top += page_rows;
    clamp();
}

static void mouse(const ui_event_t* e) {
    if (e->mouse.type == AO_MOUSE_WHEEL) { top += 3 * e->mouse.button; clamp(); return; }
    if (ui_clicked(e, &buttons[0])) back();
    else if (ui_clicked(e, &buttons[1])) go(url, top);
    else if (ui_clicked(e, &buttons[2])) visit("about:home");
    else if (ui_hit(e, buttons[2].x + buttons[2].w + 8, 0, ui_w, TOP)) start_typing();
    else if (ui_hit(e, ui_w - UI_BAR, TOP, UI_BAR, ui_h - TOP - FOOT)) {       /* that far into the page */
        int height = ui_h - TOP - FOOT;
        top = (int)((long)page.rows * (e->mouse.y - TOP) / height) - rows_seen() / 2;
        clamp();
    } else if (ui_hit(e, 0, TOP, ui_w, ui_h - TOP - FOOT)) {
        int link = link_at(e->mouse.x, e->mouse.y);
        typing = 0;
        if (link != -1) open_link(link);
    }
}

static void* memory(int size) {
    void* p = ao_sbrk((size + 15) & ~15);
    if (p != (void*)-1) return p;
    ui_message("There is not enough memory.", "OK");
    ao_exit(1);
    return 0;
}

void _start(void) {
    static char labels[] = "Back|Reload|Home";
    if (ui_open("Browser", 800, 600, draw) != 0) ao_exit(1);
    ui_row(buttons, 3, 6, 4, labels);
    body = memory(BODY_MAX);
    page.text = memory(page.text_max = 1024 * 1024);
    page.spans = memory((page.span_max = 40000) * (int)sizeof(span_t));
    page.strings = memory(page.string_max = 384 * 1024);
    page.links = memory((page.link_max = 8000) * (int)sizeof(int));
    page.anchors = memory((page.anchor_max = 4000) * (int)sizeof(anchor_t));

    if (ao_argc() > 1) {
        for (int i = 1; i < ao_argc(); i++) {       /* an address, or words to search for */
            if (i > 1) h_add(address, sizeof address, " ");
            h_add(address, sizeof address, ao_argv(i));
        }
        draw();
        open_typed();
    } else go("about:home", 0);

    for (;;) {
        ui_event_t e;
        draw();
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (e.type == UI_RESIZE) {                  /* stay at the same words */
            int at = span_at(top), text = at < page.span_count ? page.spans[at].text : 0;
            lay_out(1);
            for (at = 0; at < page.span_count && page.spans[at].text + page.spans[at].len <= text; at++) { }
            top = at < page.span_count && text ? page.spans[at].row : 0;
            clamp();
        } else if (e.type == UI_MOUSE) mouse(&e);
        else if (typing) type_address(e.key);
        else key(e.key);
    }
    ao_exit(0);
}
