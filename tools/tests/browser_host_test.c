/* Host test: the browser's addresses (net/url.c) and pages (page/), also cut and damaged ones. */
#include "../../apps/window/browser/page/page.h"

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

/* n characters of the page from at on, as UTF-8 */
static const char* seen(int at, int n) {
    static char out[4096];
    int size = 0;
    for (int i = at; i < at + n && i < page.size && size < 4000; i++) size += utf8_put(page.text[i], out + size);
    out[size] = '\0';
    return out;
}

static int reads(const char* html, const char* text) {
    read_page(html, (int)ao_strlen(html), "");
    if (ao_strcmp(seen(0, page.size), text) == 0) return 1;
    printf("[%s]\n", seen(0, page.size));
    return 0;
}

static int sound(void) {
    if (page.size < 0 || page.size > TEXT_MAX || page.nlinks > LINK_MAX || page.nhrefs > HREF_MAX || page.target > page.size) return 0;
    for (int i = 1; i <= page.nlinks; i++) if (page.link_at[i] < 0 || page.link_at[i] > page.size || page.link_href[i] >= page.nhrefs || -1 - page.link_href[i] >= page.ncontrols) return 0;
    if (page.ncontrols > CONTROL_MAX || page.nforms > FORM_MAX) return 0;
    for (int i = 0; i < page.ncontrols; i++) {
        control_t* c = &page.controls[i];
        char data[300];
        if (c->name >= page.nhrefs || c->value >= page.nhrefs || c->typed + c->room > page.nhrefs || c->form > page.nforms || (c->link && page.link_href[c->link] != -1 - i) || (c->count && c->at >= c->count)) return 0;
        control_press(&page, c, 0);
        if (form_data(&page, c->form, 0, data, sizeof data) >= (int)sizeof data) return 0;
    }
    for (int i = 0; i < page.size; i++) if ((page.attr[i] & A_LINK) > page.nlinks || (page.text[i] < ' ' && page.text[i] != '\n')) return 0;
    return 1;
}

static control_t* named(const char* name) {
    for (int i = 0; i < page.ncontrols; i++) if (ao_strcmp(page.hrefs + page.controls[i].name, name) == 0) return &page.controls[i];
    return 0;
}

static int sends(int form, const control_t* button, const char* expect) {
    char data[1024];
    int n = form_data(&page, form, button, data, sizeof data);
    if (n == (int)strlen(expect) && strcmp(data, expect) == 0) return 1;
    printf("[%s]\n", data);
    return 0;
}

static void type(const char* name, const char* text) {
    control_t* c = named(name);
    ao_strcpy(page.hrefs + c->typed, text);
    c->edited = 1;
    control_show(&page, c, (int)ao_strlen(text));
}

static void form_checks(void) {
    static const char html[] = "<form action='/s?old=1'>Find <input name=q placeholder='What?'><input type=hidden name=t value='&#1078;&amp;\xE4\xB8\xAD'>"
        "<input type=checkbox name=c><input type=checkbox name=d value=2 checked><input type=radio name=r value=1 checked><input type=radio name=r value=2>"
        "<select name=s><option value=''>All<option selected>B b </option><option value=x&amp;y>Bc</select><input type=submit><input type=submit name=go value='Go!'>"
        "<input name=off value=1 disabled><input type=file name=f></form><form method=POST action=p><input type=password name=p value=ab>"
        "<textarea name=a>1\n2</textarea><button name=b value=v>Press <b>me</b></button><button type=button>no</button><button><svg></svg></button></form><input name=alone>";
    read_page(html, (int)sizeof html - 1, "");
    CHECK(sound());                                         /* this presses every control once: read it again */
    read_page(html, (int)sizeof html - 1, "");
    CHECK(page.nforms == 2 && !page.forms[1].post && page.forms[2].post && strcmp(page.hrefs + page.forms[1].action, "/s?old=1") == 0);
    CHECK(!named("off") && !named("f") && !named("alone") && !named("t")->link && strcmp(page.hrefs + named("q")->hint, "What?") == 0);
    CHECK(sends(1, 0, "q=&t=%D0%B6%26%E4%B8%AD&d=2&r=1&s=B+b"));
    CHECK(sends(1, named("go"), "q=&t=%D0%B6%26%E4%B8%AD&d=2&r=1&s=B+b&go=Go%21"));
    CHECK(sends(2, 0, "p=ab&a=1%0D%0A2&b=v"));

    type("q", "a ж+");
    int at = page.link_at[named("q")->link];
    CHECK(strcmp(seen(at, 5), "a\u00A0ж+\u00A0") == 0 && (page.attr[at + 29] & A_LINK) == named("q")->link);
    CHECK(strcmp(seen(page.link_at[named("p")->link], 3), "**\u00A0") == 0);
    type("q", "0123456789012345678901234567890123456789");      /* longer than its place: the end is seen */
    CHECK(strcmp(seen(at, 30), "12345678901234567890123456789\u00A0") == 0);
    type("q", "a ж+");
    control_t *c = named("c"), *r = named("r"), *s = named("s");
    CHECK(control_press(&page, c, 0) && page.text[page.link_at[c->link] + 1] == 'x');
    CHECK(control_press(&page, r + 1, 0) && !r->on && page.text[page.link_at[r->link + 1] + 1] == '*');
    CHECK(control_press(&page, s, 'b') && s->at == 2 && strcmp(seen(page.link_at[s->link], 2), "Bc") == 0);
    CHECK(sends(1, 0, "q=a+%D0%B6%2B&t=%D0%B6%26%E4%B8%AD&c=on&d=2&r=2&s=x%26y"));
    CHECK(control_press(&page, s, 'z') && s->at == 2 && control_press(&page, s, 0) && s->at == 0 && !control_press(&page, named("q"), 0));
    for (int max = 1; max < 50; max++) { char data[50]; CHECK(form_data(&page, 1, 0, data, max) == -1); }
}

/* A page in cp1251: here all is UTF-8, and the server gets its own letters back. */
static void old_page_checks(void) {
    static const char html[] = "<a href='/\xEF\xFA\xF2?q=\xE6&amp;r=&#1078;&#20013;#\xE6'>x</a><form><input name=\xE8 value='\xE6&#20013;'><select name=s><option>\xC0\xE1<option>\xC1\xE2</select></form><p id=\xE6>y";
    read_page(html, (int)sizeof html - 1, "ж");
    CHECK(page.cp1251 && page.target >= 0 && page.text[page.target] == 'y');
    CHECK(strcmp(page.hrefs + page.link_href[1], "/път?q=%E6&r=%E6%26%2320013%3B#ж") == 0);
    CHECK(join("http://a.org", page.hrefs + page.link_href[1], "http://a.org/%D0%BF%D1%8A%D1%82?q=%E6&r=%E6%26%2320013%3B"));
    CHECK(sends(1, 0, "%E8=%E6%26%2320013%3B&s=%C0%E1"));
    type("и", "щ中");
    control_t* s = named("s");
    CHECK(control_press(&page, s, 0x431) && s->at == 1 && strcmp(seen(page.link_at[s->link], 2), "Бв") == 0);
    CHECK(sends(1, 0, "%E8=%F9%26%2320013%3B&s=%C1%E2"));
}

static int gives(const char* url, const char* from, int post, const char* expect) {
    char out[8192];
    int n = cookies_for(url, from, post, 100, out, sizeof out);
    if (n == (int)strlen(out) && strcmp(out, expect) == 0) return 1;
    printf("%s gets [%s]\n", url, out);
    return 0;
}

static void cookie_checks(void) {
    char big[6000];
#define A "https://www.shop.com/a/b?x=/y"
    cookies_set(A, " id=1; Path=/; HttpOnly", 100);
    cookies_set(A, "deep = 2 ", 100);                                       /* the page's folder, /a */
    CHECK(gives("https://www.shop.com/", "", 0, "id=1") && gives("https://WWW.shop.com/a/c", "", 0, "deep=2; id=1") && gives("https://www.shop.com/ab", "", 0, "id=1"));
    CHECK(gives("https://shop.com/", "", 0, "") && gives("https://x.www.shop.com/", "", 0, "") && gives("https://evilwww.shop.com/", "", 0, ""));
    cookies_set(A, "id=3; path=/", 100); CHECK(gives("https://www.shop.com/", "", 0, "id=3"));
    cookies_set(A, "id=; path=/; expires=Thu, 01 Jan 1970 00:00:00 GMT", 100); CHECK(gives("https://www.shop.com/", "", 0, ""));
    cookies_set(A, "deep=; Max-Age=0; path=/a", 100); CHECK(gives("https://www.shop.com/a/", "", 0, ""));
    cookies_set(A, "t=1; path=/; expires=Thu, 01 Jan 1970 00:00:00 GMT; max-age=5", 100); CHECK(gives("https://www.shop.com/", "", 0, "t=1"));
    cookies_set("https://www.shop.com/", "t=1; path=/; max-age=5", 90); CHECK(gives("https://www.shop.com/", "", 0, ""));

    /* For a whole domain, but only one's own */
    cookies_set(A, "all=1; Domain=.Shop.com; path=/", 100); CHECK(gives("https://pay.shop.com/", "", 0, "all=1") && gives("https://shop.com/", "", 0, "all=1") && gives("https://myshop.com/", "", 0, ""));
    cookies_set(A, "all=; Domain=shop.com; path=/; max-age=0", 100); CHECK(gives("https://pay.shop.com/", "", 0, ""));
    cookies_set(A, "e=1; domain=com; path=/", 100); cookies_set(A, "e=1; domain=bank.com; path=/", 100); cookies_set("https://a.co.uk/", "e=1; domain=co.uk; path=/", 100);
    cookies_set("http://10.0.0.1/", "e=1; domain=0.0.1; path=/", 100); cookies_set(A, "e=1; domain=x.www.shop.com", 100);
    CHECK(gives("https://bank.com/", "", 0, "") && gives("https://b.co.uk/", "", 0, "") && gives("https://a.co.uk/", "", 0, "") && gives(A, "", 0, "") && gives("http://10.0.0.1/", "", 0, ""));
    cookies_set("https://mail.abv.bg/", "m=1; domain=abv.bg; path=/", 100); CHECK(gives("https://abv.bg/", "", 0, "m=1"));
    cookies_set("http://localhost:80/", "l=1; domain=localhost", 100); CHECK(gives("http://localhost:81/", "", 0, "l=1"));

    /* Only over HTTPS, and not to be replaced from outside it */
    cookies_set("https://s.org/", "k=1; secure", 100); cookies_set("http://s.org/", "k=2", 100); cookies_set("http://s.org/", "n=1; secure", 100);
    CHECK(gives("http://s.org/", "", 0, "") && gives("https://s.org/", "", 0, "k=1"));
    cookies_set("https://s.org/", "__Host-a=1; secure; path=/x", 100); cookies_set("https://s.org/", "__Secure-a=1", 100); cookies_set("https://s.org/", "__Host-b=1; secure; path=/", 100);
    CHECK(gives("https://s.org/x", "", 0, "k=1; __Host-b=1"));

    /* Another site's links and forms */
    cookies_set("https://bank.com/", "lax=1", 100); cookies_set("https://bank.com/", "strict=1; SameSite=Strict", 100); cookies_set("https://bank.com/", "none=1; SameSite=None; Secure", 100);
    CHECK(gives("https://bank.com/", "", 1, "lax=1; strict=1; none=1") && gives("https://bank.com/", "https://www.bank.com/form", 1, "lax=1; strict=1; none=1"));
    CHECK(gives("https://bank.com/", "https://evil.com/", 0, "lax=1; none=1") && gives("https://bank.com/", "https://evil.com/bank.com", 1, "none=1"));

    /* Damaged, too long, too many */
    static const char* const odd[] = { "", ";", "=", "=x", "x", "a=1\r\nEvil: 1", "a=\x01", "a=1; path", "a=1; domain", "a=1; max-age", ";;;=;", "a=1; path=; domain=; expires=" };
    for (unsigned i = 0; i < sizeof odd / sizeof odd[0]; i++) for (size_t n = 0; n <= strlen(odd[i]); n++) {
        char* copy = malloc(n + 1);
        memcpy(copy, odd[i], n); copy[n] = '\0';
        cookies_set("https://odd.com/", copy, 100);
        free(copy);
    }
    CHECK(gives("https://odd.com/", "", 0, "a=1"));
    memset(big, 'x', sizeof big); memcpy(big, "big=", 4);
    big[5000] = '\0'; cookies_set("https://big.com/", big, 100); CHECK(gives("https://big.com/", "", 0, ""));
    big[4095] = '\0'; cookies_set("https://big.com/", big, 100); CHECK(gives("https://big.com/", "", 0, big));
    big[0] = 'c'; cookies_set("https://big.com/", big, 100); big[0] = 'd'; cookies_set("https://big.com/", big, 100);
    char out[8192]; CHECK(cookies_for("https://big.com/", "", 0, 100, out, sizeof out) == 4095);        /* two of them have no room */
    for (int i = 0; i < 500; i++) { char c[32]; sprintf(c, "n%d=1", i); cookies_set("https://many.com/", c, 100); }
    CHECK(gives("https://s.org/", "", 0, "k=1; __Host-b=1"));                /* the others keep theirs */
    CHECK(cookies_for("https://many.com/", "", 0, 100, out, sizeof out) == 20 * 6 + 19 * 2);
    for (int i = 0; i < 500; i++) { char u[64]; sprintf(u, "https://n%d.com/", i); cookies_set(u, "a=1", 100); }
    CHECK(gives("https://n499.com/", "", 0, "a=1") && gives("https://s.org/", "", 0, ""));
}

static const char answer[] = "<title>FrogFind!</title><form action=\"/\"><input type=\"text\" size=\"30\" name=\"q\" value=\"a &amp; b\"><a href=\"/options\">Options</a></form>"
    "<hr><br><a href=\"/read?a=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FA_%26_B%2F&amp;k=x1\"><font size=\"4\"><b>A &amp; B</b></font></a><br>"
    "<a href=\"/read?a=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FA_%26_B%2F&amp;k=x1\"><font>https://en.wikipedia.org/</font></a><br>Two <b>letters</b>.<br><br><br>"
    "<a href=\"/read?a=http%3A%2F%2Fx.org%2F%22%3E%3Cb&amp;k=x1\"><b>X</b></a><br><a href=\"/read?a=http%3A%2F%2Fx.org&amp;k=x1\">x.org</a><br>&#1042;<br><br>\n<hr>\n"
    "<center>Page 1 | <a href=\"/?q=a&p=2\">Next Page &gt;</a></center><br><a href=\"/more\"></a>";

static char found[65536];

static int holds(const char* s, const char* part) {
    size_t n = strlen(part);
    for (; *s; s++) if (strncmp(s, part, n) == 0) return 1;
    return 0;
}

static const char* results(const char* in, int size, int max) {
    char* copy = malloc((size_t)size + !size);              /* its own block: reading on is noticed */
    memcpy(copy, in, (size_t)size);
    int n = search_page(copy, size, found, max);
    free(copy);
    CHECK(n >= 0 && n < max);
    found[n] = '\0';
    return found;
}

static void search_checks(void) {
    const char* p = results(answer, sizeof answer - 1, sizeof found);
    CHECK(holds(p, "name=\"q\" value=\"a &amp; b\""));
    CHECK(holds(p, "<code>en.wikipedia.org/wiki/A_&amp;_B</code><br><a href=\"https://en.wikipedia.org/wiki/A_&amp;_B/\">"));
    CHECK(holds(p, "A &amp; B") && holds(p, "Two  letters .") && holds(p, "&#1042;"));
    CHECK(holds(p, "<a href=\"http://x.org/%22%3E%3Cb\">"));        /* it cannot get out of its quotes */
    CHECK(holds(p, "<a href=\"/read?a=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FA_%26_B%2F&amp;k=x1\">Only the text</a>"));
    CHECK(holds(p, "<a href=\"/?q=a&p=2\">Next Page") && !holds(p, "options") && !holds(p, "/more"));
    CHECK(!results("<h1>Something else</h1>", 23, sizeof found)[0]);
    CHECK(!results("name=\"q\" value=\"x\">", 20, sizeof found)[0]);
    for (int n = 0; n < (int)sizeof answer; n++) results(answer, n, sizeof found);
    for (int max = 1; max < 2000; max += 7) results(answer, sizeof answer - 1, max);
    unsigned r = 1;
    static char wild[sizeof answer];
    for (int k = 0; k < 20000; k++) {
        memcpy(wild, answer, sizeof answer);
        for (int i = 0; i < 6; i++) { r = r * 1103515245u + 12345u; wild[(r >> 8) % (sizeof answer - 1)] = "<>\"&%a/"[(r >> 4) % 7]; }
        char* copy = malloc(sizeof answer - 1);
        memcpy(copy, wild, sizeof answer - 1);
        int n = search_page(copy, sizeof answer - 1, found, sizeof found);
        free(copy);
        if (n < 0 || n >= (int)sizeof found) { CHECK(0); break; }
    }
    char to[URL_MAX], big[URL_MAX + 1];
    CHECK(are_words("two words") && are_words("cat") && are_words("what is 1.5") && !are_words("a.org") && !are_words("localhost") && !are_words("host:80/x") && !are_words("http://x/a b"));
    CHECK(search_address("a&b \xD0\xB6+1", to) == 0 && strcmp(to, SEARCH_URL "a%26b+%D0%B6%2B1") == 0);
    memset(big, '&', URL_MAX); big[URL_MAX] = '\0'; CHECK(search_address(big, to) == -1);
    memset(big, 'a', URL_MAX); CHECK(search_address(big, to) == -1);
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
    CHECK(reads("x<br><br>y &lt;z&gt; &#1078;&#x416; &bogus; & 1<2 AT&T", "x\n\ny <z> жЖ &bogus; & 1<2 AT&T"));
    CHECK(reads("Ж–é€\xE4\xB8\xAD \xC6\xE8 \xED\xA0\x80", "Ж-eEUR\uFFFD \uFFFD\uFFFD \uFFFD\uFFFD\uFFFD") && !page.cp1251);      /* no such character here; damaged */
    CHECK(reads("<title>\xC6</title>\xC6\xE8\xE2 \xAB&#1078;&hellip;\xBB", "Жив «ж...»") && page.cp1251 && strcmp(page.title, "Ж") == 0);
    CHECK(reads("<meta charset=\"Windows-1251\">a", "a") && page.cp1251 && reads("<meta charset=utf-8>a", "a") && !page.cp1251 && reads("charset=", "charset=") && !page.cp1251);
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
    CHECK(ao_strcmp(seen(0, page.size), "a &amp; <b>\n\nc") == 0);

    form_checks();
    old_page_checks();
    cookie_checks();
    search_checks();

    /* Every beginning of a page, and pages with some bytes changed. */
    static const char all[] = "<!DOCTYPE html><title>T&eacute;</title><base href=\"/q\"><h2 id='b'>H</h2><!-- c --><ul><li><a href=\"x&#38;y\" id=b>l\xD0\xB6</a><ol><li>"
                              "<img alt='a&lt;' src=x></ol></ul><blockquote><pre> x\n\n y</pre></blockquote><svg></svg><table><tr><td>1</td><th>2</table><script>1</script><form action=a method=post><input name=x value='&#x20AC;'><input type=radio><select name=s><option value=1>a<option selected>b</select><textarea>t</textarea><button>b</button></form><hr/>&#x10FFFF;&#99999999999;";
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
    for (int i = 0; i + 10 <= RAW_MAX; i += 10) ao_memcpy(large + i, "<input a> ", 10);
    ao_memcpy(large, "<form>    ", 10);
    html_read(&page, large, RAW_MAX, "");
    CHECK(page.ncontrols > 900 && page.ncontrols <= CONTROL_MAX && page.nhrefs <= HREF_MAX);
    for (int i = 0; i + 5 <= RAW_MAX; i += 5) ao_memcpy(large + i, "<svg>", 5);
    html_read(&page, large, RAW_MAX, "");                    /* must not take minutes */
    CHECK(sound());

    if (failed) return 1;
    printf("PASS browser (%d checks)\n", checks);
    return 0;
}
