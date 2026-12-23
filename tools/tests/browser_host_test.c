/* Host test: the browser's addresses (apps/browser/url.c) and pages (html.c), also cut and damaged ones. */
#include "../../apps/browser/browser.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static page_t page;

static int join(const char* base, const char* ref, const char* expect) {
    char out[URL_MAX];
    if (url_join(base, ref, out) != 0) return !expect;
    if (expect && ao_strcmp(out, expect) == 0) return 1;
    printf("%s + %s = %s\n", base, ref, out);
    return 0;
}

/* The text is a buffer of exactly its size, so that the sanitizers see a read past it. */
static void read_page(const char* s, int n, const char* target) {
    char* copy = malloc((size_t)n);
    if (n) memcpy(copy, s, (size_t)n);
    html_read(&page, copy, n, target);
    free(copy);
}

static int reads(const char* html, const char* text) {
    read_page(html, (int)ao_strlen(html), "");
    page.text[page.size] = '\0';
    if (ao_strcmp(page.text, text) == 0) return 1;
    printf("[%s]\n", page.text);
    return 0;
}

static int sound(void) {
    if (page.size < 0 || page.size > TEXT_MAX || page.nlinks > LINK_MAX || page.nhrefs > HREF_MAX || page.target > page.size) return 0;
    for (int i = 1; i <= page.nlinks; i++) if (page.link_at[i] < 0 || page.link_at[i] > page.size || page.link_href[i] >= page.nhrefs) return 0;
    for (int i = 0; i < page.size; i++) if ((page.attr[i] & A_LINK) > page.nlinks || ((unsigned char)page.text[i] < ' ' && page.text[i] != '\n')) return 0;
    return 1;
}

int main(void) {
    const char* b = "https://a.org/x/y.html?q=1";
    CHECK(join(b, "z.html", "https://a.org/x/z.html"));
    CHECK(join(b, "/z", "https://a.org/z"));
    CHECK(join(b, "//b.org/z", "https://b.org/z"));
    CHECK(join(b, "?p=2", "https://a.org/x/y.html?p=2"));
    CHECK(join(b, "#part", b) && join(b, "", b));
    CHECK(join(b, "HTTP://b.org", "HTTP://b.org/"));
    CHECK(join(b, "http://b.org?x", "http://b.org/?x"));
    CHECK(join(b, "../../../z/./w/..", "https://a.org/z/"));
    CHECK(join(b, "a/../../k?u=../v", "https://a.org/k?u=../v"));
    CHECK(join(b, "a:b", 0) && join(b, "javascript:alert(1)", 0) && join(b, "mailto:x@y.z", 0) && join("", "z", 0));
    CHECK(join(b, " a b\n\xD0\xB6 ", "https://a.org/x/a%20b%D0%B6"));
    CHECK(join("https://a.org", "z", "https://a.org/z"));
    char big[2 * URL_MAX];
    for (int n = URL_MAX - 40; n < URL_MAX + 40; n++) {      /* around the limit */
        char out[URL_MAX];
        ao_memset(big, 'a', sizeof big);
        big[n] = '\0';
        if (url_join(b, big, out) == 0) CHECK(ao_strlen(out) < URL_MAX);
        ao_memcpy(big, "http://", 7);
        if (url_join(b, big, out) == 0) CHECK(ao_strlen(out) < URL_MAX);
    }

    CHECK(reads("<html><head><title>A &amp; B\n c</title><style>p{}</style></head><body><h1>Big</h1><p>one\n  two</p><p>three", "Big\n\none two\n\nthree"));
    CHECK(ao_strcmp(page.title, "A & B c") == 0 && (page.attr[0] & A_HEADING) && !(page.attr[6] & A_HEADING));
    CHECK(reads("a <b>b</b><script>if (1 < 2) '<p>';</script > c<!-- <p> -- > x -->d", "a b cd"));
    CHECK(reads("<ul><li>x<ul><li>y</ul><li>z</ul><ol><li>p<li>q</ol>", "* x\n* y\n* z\n\n1. p\n2. q"));
    CHECK(reads("<pre>a  b\n\tc</pre>d", "a  b\n    c\n\nd"));
    CHECK(reads("<table><tr><td>1<td>2</tr><tr><td>3</table>", "1  2\n3"));
    CHECK(reads("x<br><br>y &lt;z&gt; &#1078;&#x416; &bogus; & 1<2 AT&T", "x\n\ny <z> \xE6\xC6 &bogus; & 1<2 AT&T"));
    CHECK(reads("\xD0\x96\xE2\x80\x93\xC3\xA9\xE2\x82\xAC\xE4\xB8\xAD \xC6\xE8\xE2", "\xC6-eEUR? \xC6\xE8\xE2"));        /* UTF-8, then the page 1251 */
    CHECK(reads("<svg><title>no</title></svg>q<img alt='p&quot;'><select><option>1</select>", "q[p\"]"));
    CHECK(reads("<svg>open", "open") && reads("", "") && reads("<", "<") && reads("</", "</") && reads("&#", "&#"));

    CHECK(reads("<a href='/a?x=1&amp;y=2'>one</a> <a name=top>no</a><a href=b.html><img alt=\"\"></a> <A HREF=c>two <b>three</b></A> end", "one no two three end"));
    CHECK(page.nlinks == 3 && ao_strcmp(page.hrefs + page.link_href[1], "/a?x=1&y=2") == 0 && ao_strcmp(page.hrefs + page.link_href[3], "c") == 0);
    CHECK((page.attr[0] & A_LINK) == 1 && !(page.attr[3] & A_LINK) && (page.attr[7] & A_LINK) == 3 && (page.attr[10] & A_LINK) == 3 && !(page.attr[page.size - 1] & A_LINK));
    CHECK(page.link_at[3] == 7 && page.link_at[2] == page.size);

    const char* parts = "<base href='http://z/'><p id=a>one<p id=\"b\">two<p id=bc>three";
    read_page(parts, (int)ao_strlen(parts), "b");
    CHECK(page.target == 5 && ao_strcmp(page.base, "http://z/") == 0);
    read_page(parts, (int)ao_strlen(parts), "c");
    CHECK(page.target == -1);

    text_read(&page, "a &amp; <b>\r\n\r\nc", 16);
    page.text[page.size] = '\0';
    CHECK(ao_strcmp(page.text, "a &amp; <b>\n\nc") == 0);

    /* Every beginning of a page, and pages with some bytes changed. */
    static const char all[] = "<!DOCTYPE html><title>T&eacute;</title><base href=\"/q\"><h2 id='b'>H</h2><!-- c --><ul><li><a href=\"x&#38;y\" id=b>l\xD0\xB6</a><ol><li>"
                              "<img alt='a&lt;' src=x></ol></ul><blockquote><pre> x\n\n y</pre></blockquote><svg></svg><table><tr><td>1</td><th>2</table><script>1</script><hr/>&#x10FFFF;&#99999999999;";
    int n = (int)sizeof all - 1, bad = 0;
    for (int i = 0; i <= n; i++) { read_page(all, i, "b"); bad += !sound(); }
    CHECK(!bad);
    unsigned seed = 1;
    for (int k = 0; k < 20000; k++) {
        char copy[sizeof all];
        ao_memcpy(copy, all, sizeof all);
        for (int i = 0; i < 6; i++) {
            seed = seed * 1103515245u + 12345u;
            unsigned r = seed >> 8;
            copy[r % (unsigned)n] = "<>/&;\"'= \0a\xD0"[(r >> 12) % 12];
        }
        html_read(&page, copy, n, "b");
        bad += !sound();
    }
    CHECK(!bad);

    /* More than there is room for. */
    static char large[RAW_MAX];
    for (int i = 0; i + 14 <= RAW_MAX; i += 14) ao_memcpy(large + i, "<a href=abc>x ", 14);
    html_read(&page, large, RAW_MAX, "");
    CHECK(sound() && page.nlinks == LINK_MAX);
    ao_memset(large, 'x', sizeof large);
    html_read(&page, large, RAW_MAX, "");
    CHECK(sound() && page.size == TEXT_MAX);
    for (int i = 0; i + 5 <= RAW_MAX; i += 5) ao_memcpy(large + i, "<svg>", 5);
    html_read(&page, large, RAW_MAX, "");                    /* must not take minutes */
    CHECK(sound());

    if (failed) return 1;
    printf("PASS browser (%d checks)\n", checks);
    return 0;
}
