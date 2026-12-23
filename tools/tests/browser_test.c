/* Host test: how browser.aob reads pages and addresses (apps/html.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "html.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static page_t pg;

static void room(int text, int spans, int strings, int links, int anchors) {
    free(pg.text); free(pg.spans); free(pg.strings); free(pg.links); free(pg.anchors);
    pg.text = malloc((size_t)text); pg.text_max = text;
    pg.spans = malloc((size_t)spans * sizeof *pg.spans); pg.span_max = spans;
    pg.strings = malloc((size_t)strings); pg.string_max = strings;
    pg.links = malloc((size_t)links * sizeof *pg.links); pg.link_max = links;
    pg.anchors = malloc((size_t)anchors * sizeof *pg.anchors); pg.anchor_max = anchors;
}

/* The rows as they are seen, each with a '|' at its end. The page is its own block, without a '\0'. */
static const char* shown(const char* html, int size, int width, int is_html, int cp1251) {
    static char out[100000];
    char* body = malloc((size_t)size + !size);
    memcpy(body, html, (size_t)size);
    html_layout(&pg, body, size, width, is_html, cp1251, 0);
    free(body);
    int n = 0, row = 0, col = 0;
    for (int i = 0; i < pg.span_count; i++) {
        span_t* s = &pg.spans[i];
        while (row < s->row && n < 90000) { out[n++] = '|'; row++; col = 0; }
        while (col < s->col) { out[n++] = ' '; col++; }
        for (int k = 0; k < s->len && n < 90000; k++, col++) out[n++] = pg.text[s->text + k];
    }
    out[n] = '\0';
    return out;
}
static const char* page(const char* html) { return shown(html, (int)strlen(html), 40, 1, 0); }
static void reads(int line, const char* html, const char* want) {
    const char* got = page(html);
    checks++;
    if (strcmp(got, want)) { printf("FAIL line %d: \"%s\" not \"%s\"\n", line, got, want); failed++; }
}
#define READS(html, want) reads(__LINE__, html, want)

static void test_text(void) {
    READS("", "");
    READS("  one \n two  ", "one two");
    READS("<p>one<p>two</p><div>three</div>", "one||two||three");
    READS("a<br>b<br><br>c", "a|b||c");
    READS("<h1>Big</h1>text", "Big||text");
    READS("a <b>bold</b>, <i>x</i>y", "a bold, xy");
    READS("0123456789012345678901234567 0123456789 0123456", "0123456789012345678901234567 0123456789|0123456");
    READS("<ul><li>one<li>two<ul><li>in</ul></ul>end", "  * one|  * two|      * in||end");
    READS("<ol><li>one</li><li>two</li></ol>", " 1. one| 2. two");
    READS("<pre>a  b\n\tc\n\nd</pre>e", "a  b|        c||d||e");
    READS("<table><tr><td>a</td><td>b</td></tr><tr><td>c</td></tr></table>", "a  b|c");
    READS("<table><tr><td>1.</td><td><center><div></div></center></td><td><div>a</div></td></tr><tr><td><p>b</table>", "1.  a|b");
    READS("x<script>if (a<b) '</p>'</script>y<style>p{}</style><!-- <p> -->z", "xyz");
    READS("&lt;a&gt; &amp;&nbsp;&#65;&#x42; &bogus; AT&T", "<a> & AB &bogus; AT&T");
    READS("1 < 2 <3", "1 < 2 <3");
    READS("caf\xC3\xA9 \xE2\x80\x9Cq\xE2\x80\x9D \xE2\x80\xA6 \xC3\x81\xC3\x9F \xE2\x86\x92 \xE6\xBC\xA2", "caf\x82 \xBB" "q\xBC \xBE Ass -> ?");
    READS("\xD0\x97\xD0\xB4\xD1\x80\xD0\xB0\xD0\xB2\xD0\xB5\xD0\xB9", "\xC7\xE4\xF0\xE0\xE2\xE5\xE9");
    READS("<img src=x alt='A cat'><img src=y>", "[A cat]");
    CHECK(!strcmp(shown("\xC7\xE4\xF0\xE0\xE2", 5, 40, 1, 1), "\xC7\xE4\xF0\xE0\xE2"));
    for (int c = 0; c < 256; c++) {                     /* every letter survives a file */
        char utf8[4] = "";
        const char* p = utf8;
        int n = utf8_put(utf8, letter_code((unsigned char)c));
        CHECK(letter_of(utf8_get(&p, utf8 + n)) == c && p == utf8 + n);
    }
    READS("<form><input name=a value='\xD0\x97\xD0\xB4'><input type=submit value='\xD0\x94\xD0\xB0'>", "[\xC7\xE4______________________] [\xC4\xE0]");
    char tight[9] = "/\xD0\x97";
    CHECK(url_ascii(tight, 8) == 0 && !strcmp(tight, "/%D0%97") && url_ascii(strcpy(tight, "/\xD0\x97"), 7) == -1);
    CHECK(!strcmp(shown("<b>a\r\n b", 9, 40, 0, 0), "<b>a| b"));
    page("<title> A &amp;\n page </title>x");
    CHECK(!strcmp(pg.title, "A & page "));
    page("<p id=top>a<p>b<p id='low'>c");
    CHECK(anchor_row(&pg, "top") == 0 && anchor_row(&pg, "low") == 4 && anchor_row(&pg, "no") == -1);
}

static void test_links(void) {
    READS("<a href='/a?x=1&amp;y=2' title=\"a>b\">one link</a> and <A HREF=b.html>two</A>", "one link and two");
    CHECK(pg.link_count == 2 && !strcmp(pg.strings + pg.links[0], "/a?x=1&y=2") && !strcmp(pg.strings + pg.links[1], "b.html"));
    CHECK(pg.span_count == 3 && pg.spans[0].link == 0 && pg.spans[0].len == 8 && pg.spans[1].link == -1 && pg.spans[2].link == 1);
}

static void test_forms(void) {
    char url[URL_MAX];
    READS("<form action=/find><input type=hidden name=l value='b g'><input name=q value=cat><input type=submit value='Go now'></form>",
          "[cat_____________________] [Go now]");
    CHECK(pg.field_count == 3 && pg.fields[1].type == F_TEXT && pg.fields[2].type == F_SUBMIT);
    strcpy(pg.fields[1].value, "a&b c");
    CHECK(form_url(&pg, 0, 2, "http://x.org/p/q?z", url) == 0 && !strcmp(url, "http://x.org/find?l=b+g&q=a%26b+c"));
    READS("<form method=post><button name=b value=1>Send</button></form>", "[Send]");
    CHECK(pg.forms[0].post && form_url(&pg, 0, 0, "http://x.org/p", url) == 0 && !strcmp(url, "http://x.org/p?b=1"));
    CHECK(form_url(&pg, -1, 0, "http://x.org/", url) == -1);
}

static void joins(int line, const char* base, const char* ref, const char* want) {
    char out[URL_MAX];
    int r = url_join(base, ref, out);
    checks++;
    if (want ? r || strcmp(out, want) : !r) { printf("FAIL line %d: %s\n", line, out); failed++; }
}
#define JOINS(base, ref, want) joins(__LINE__, base, ref, want)

static void test_urls(void) {
    url_t u;
    CHECK(url_parse("http://Example.com", &u) == 0 && !u.https && u.port == 80 && !strcmp(u.host, "example.com") && !*u.path);
    CHECK(url_parse("https://a.b:8443/x?y", &u) == 0 && u.https && u.port == 8443 && !strcmp(u.path, "/x?y"));
    CHECK(url_parse("ftp://a", &u) && url_parse("http://", &u) && url_parse("http://a:0/", &u) && url_parse("http://a:99999/", &u) && url_parse("http://a@b/", &u));
    JOINS("http://a.b/c/d?e#f", "g", "http://a.b/c/g");
    JOINS("http://a.b/c/d?e#f", "/g", "http://a.b/g");
    JOINS("http://a.b/c/d?e#f", "?g", "http://a.b/c/d?g");
    JOINS("http://a.b/c/d?e#f", "#g", "http://a.b/c/d?e#g");
    JOINS("https://a.b/c/d", "//x.y/z", "https://x.y/z");
    JOINS("http://a.b", "g", "http://a.b/g");
    JOINS("http://a.b/c/d/e", "../g", "http://a.b/c/g");
    JOINS("http://a.b/c/d/e", "../../../g/./h/..", "http://a.b/g/");
    JOINS("http://a.b/c", " https://x.y/a/../b?q=/../ ", "https://x.y/b?q=/../");
    JOINS("http://a.b/c", "mailto:x@y", 0);
    JOINS("http://a.b/c", "javascript:void(0)", 0);
    JOINS("http://a.b/c", "x\r\nHost: evil", 0);
    JOINS("file:/docs/a.html", "b.html", "file:/docs/b.html");
}

/* Pages of rubbish: nothing may be read or written outside, whatever the limits are. */
static void test_rubbish(void) {
    static const char* const bits[] = { "<", ">", "</", "<!--", "-->", "<a href=", "\"", "'", "=", "&", "&#", ";", "<ul>", "</ul>", "<li>", "<ol>", "<pre>", "\n", "\t", " ",
        "<input name=a value=", "<form action=", "<button>", "<title>", "</title>", "<h1>", "<hr>", "<td>", "<blockquote>", "id=x", "abc", "\xE2\x80", "\xD0\x97", "\xFF",
        "<script>", "</script>", "/", "x", "type=submit", "<img alt=", "<br>", "99999999999", "wordwordwordwordwordwordwordwordwordwordword" };
    char html[3000], url[URL_MAX];
    unsigned seed = 1;
    for (int round = 0; round < 5000; round++) {
        int n = 0;
        if (round % 250 == 0) room(1 + round / 5, 1 + round / 25, 1 + round / 12, 1 + round / 200, 1 + round / 200);
        for (int k = 0; k < 60; k++) {
            seed = seed * 1103515245u + 12345u;
            const char* b = bits[(seed >> 16) % (sizeof bits / sizeof bits[0])];
            memcpy(html + n, b, strlen(b)); n += (int)strlen(b);
        }
        shown(html, n, 1 + (int)(seed >> 20) % 100, round % 7 != 0, round % 5 == 0);
        html[n] = '\0';
        url_join("http://a.b/c/d", html, url);
        for (int f = 0; f < pg.form_count; f++) form_url(&pg, f, 0, "http://a.b/c", url);
    }
    checks++;
    char longest[5000];
    memset(longest, 'a', sizeof longest); longest[4999] = '\0';
    CHECK(url_join("http://a.b/", longest, url) == -1 && url_join(longest, "b", url) == -1);
}

int main(void) {
    room(50000, 2000, 50000, 200, 200);
    test_text();
    test_links();
    test_forms();
    test_urls();
    test_rubbish();
    if (failed) return 1;
    printf("PASS browser (%d checks)\n", checks);
    return 0;
}
