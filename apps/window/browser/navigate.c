/* From one page to another. */
#include "browser.h"

#define DATA_MAX (32 * 1024)            /* what a form may send */
#define HISTORY 16

char url[URL_MAX];
static char raw[RAW_MAX];
static int raw_size;                    /* -1: what is shown did not come from a server */
static int is_html, whole;
static char from[URL_MAX];              /* the page that led to this one, "": none */
static struct { char url[URL_MAX]; int top; } past[HISTORY];
static int npast;
static char sent[DATA_MAX];             /* the form that the page is the answer to */
static int posted;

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

static const char home_page[] =
    "<title>Browser</title><h1>AO OS</h1><form action='https://frogfind.com/'><input name=q placeholder='Words to look for'> <input type=submit value=Search></form>"
    "<p><a href='https://en.wikipedia.org/wiki/Main_Page'>Wikipedia</a> | <a href='https://bg.wikipedia.org/'>&#1059;&#1080;&#1082;&#1080;&#1087;&#1077;&#1076;&#1080;&#1103;</a> | "
    "<a href='https://news.ycombinator.com/'>Hacker News</a> | <a href='https://github.com/AleksandarOvcharov/ao-os'>AO OS on GitHub</a>"
    "<pre>Type an address or words to look for above, and press Enter.\n\n"
    "Tab         the next link or field, Enter opens or sends it\nBackspace   back\nCtrl+L      the address\nCtrl+C      copy the address of the link or the page\nCtrl+R      load the page again</pre>"
    "<p>Pages are shown as text: without pictures and scripts.<br>Who has logged in stays so until the browser is closed.";

/* Shows what is in raw. */
static void show(const char* target) {
    if (is_html) html_read(&page, raw, raw_size, target);
    else text_read(&page, raw, raw_size);
    layout(0);
    chosen = 0;
    scroll_to(page.target >= 0 ? line_of(page.target) : 0);
    ao_window_title(page.title[0] ? page.title : "Browser");
    ao_strcpy(status, whole ? "" : "The page is not complete.");
}

void show_message(const char* title, const char* text) {
    text_read(&page, text, (int)ao_strlen(text));
    raw_size = -1;
    layout(0);
    chosen = 0;
    ao_window_title(title);
    status[0] = '\0';
}

static const char* fragment(const char* s) {
    while (*s && *s != '#') s++;
    return *s ? s + 1 : "";
}

/* The page at to, which is a whole address. page_from: the one whose link or form leads there, or "". data: a form to send there, or 0. */
static void load(const char* to, const char* page_from, const char* target, const char* data) {
    if (page_from != from) ao_strcpy(from, begins(page_from, "about:") ? "" : page_from);
    reply_t reply = { "", 0, 0 };
    const char* why = 0;
    if (to != url) ao_strcpy(url, to);
    ao_strcpy(field, url);
    field_at = -1;
    ao_strcpy(status, "Connecting...");
    draw();
    if (ao_strcmp(url, HOME) == 0) {
        raw_size = (int)sizeof home_page - 1;
        ao_memcpy(raw, home_page, (size_t)raw_size);
        is_html = whole = 1;
        posted = 0;
        show("");
        field[0] = '\0';
        field_at = 0;
        return;
    }
    raw_size = fetch(url, from, &data, raw, &reply, progress, &why);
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
    if (is_html && reply.status == 200 && begins(url, SEARCH_URL)) {
        static char found[RAW_MAX / 4];
        int n = search_page(raw, raw_size, found, sizeof found);
        if (n) { ao_memcpy(raw, found, (size_t)n); raw_size = n; }
    }
    show(target);
}

static void remember(void) {
    if (!url[0]) return;
    if (npast == HISTORY) { for (int i = 1; i < HISTORY; i++) past[i - 1] = past[i]; npast--; }
    ao_strcpy(past[npast].url, url);
    past[npast++].top = top;
}

void home(void) { remember(); load(HOME, "", "", 0); }

void back(void) {
    if (!npast) return;
    int line = past[--npast].top;
    if (raw_size < 0 || posted || ao_strcmp(past[npast].url, url) != 0) load(past[npast].url, "", "", 0);
    else chosen = 0;
    if (raw_size >= 0) scroll_to(line);
}

void reload(void) {
    if (url[0] && (!posted || ui_message("Send the form again?", "Yes|No") == 0)) load(url, from, "", posted ? sent : 0);
}

const char* base(void) {
    static char from[URL_MAX];
    return page.base[0] && url_join(url, page.base, from) == 0 ? from : url;
}

void send_form(int form, const control_t* pressed) {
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
    load(to, url, "", f->post ? sent : 0);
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
    else load(to, url, target, 0);
}

/* Enter or a click. */
void activate(int link) {
    control_t* c = control_of(link);
    if (!c) { follow(link); return; }
    take(link);
    if (c->type == C_SUBMIT) send_form(c->form, c);
    else control_press(&page, c, 0);
}

/* The address as somebody types it: without a scheme it is https. Or words to look for. */
void go(void) {
    static char typed[URL_MAX * 3 + 9], to[URL_MAX];
    int n = 0, has = 0;
    for (const char* p = field; *p && *p != '/'; p++) has |= p[0] == ':' && p[1] == '/' && p[2] == '/';
    if (!field[0]) return;
    if (ao_strcmp(field, HOME) == 0) { home(); return; }
    if (are_words(field)) {
        n = cp1251_to_utf8(field, (int)ao_strlen(field), typed);
        typed[n] = '\0';
        if (search_address(typed, to) != 0) { ao_strcpy(status, "This is too much to look for."); return; }
        remember();
        load(to, "", "", 0);
        return;
    }
    if (!has) { ao_strcpy(typed, "https://"); n = 8; }
    n += cp1251_to_utf8(field, (int)ao_strlen(field), typed + n);
    typed[n] = '\0';
    if (url_join("", typed, to) != 0) { ao_strcpy(status, "This is not a web address."); return; }
    remember();
    load(to, "", fragment(typed), 0);
}
