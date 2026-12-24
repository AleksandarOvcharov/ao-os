/* Host test: the page of search results (apps/search.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma GCC diagnostic ignored "-Wunused-function"
#include "html.h"
#include "search.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static const char answer[] = "<title>FrogFind!</title><form action=\"/\"><input type=\"text\" size=\"30\" name=\"q\" value=\"a &amp; b\"><a href=\"/options\">Options</a></form>"
    "<hr><br><a href=\"/read?a=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FA_%26_B%2F&amp;k=x1\"><font size=\"4\"><b>A &amp; B</b></font></a><br>"
    "<a href=\"/read?a=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FA_%26_B%2F&amp;k=x1\"><font>https://en.wikipedia.org/</font></a><br>Two <b>letters</b>.<br><br><br>"
    "<a href=\"/read?a=http%3A%2F%2Fx.org%2F%22%3E%3Cb&amp;k=x1\"><b>X</b></a><br><a href=\"/read?a=http%3A%2F%2Fx.org&amp;k=x1\">x.org</a><br>&#1042;<br><br>\n<hr>\n"
    "<center>Page 1 | <a href=\"/?q=a&p=2\">Next Page &gt;</a></center><br><a href=\"/more\"></a>";

static char out[65536];

static int has(const char* s, const char* part) {
    size_t n = strlen(part);
    for (; *s; s++) if (strncmp(s, part, n) == 0) return 1;
    return 0;
}

static const char* page(const char* in, int size, int max) {
    char* copy = malloc((size_t)size + !size);              /* its own block: reading on is noticed */
    memcpy(copy, in, (size_t)size);
    int n = search_page(copy, size, out, max);
    free(copy);
    CHECK(n >= 0 && n < max);
    out[n] = '\0';
    return out;
}

int main(void) {
    const char* p = page(answer, sizeof answer - 1, sizeof out);
    CHECK(has(p, "name=\"q\" value=\"a &amp; b\""));
    CHECK(has(p, "<code>en.wikipedia.org/wiki/A_&amp;_B</code><br><a href=\"https://en.wikipedia.org/wiki/A_&amp;_B/\">"));
    CHECK(has(p, "A &amp; B") && has(p, "Two  letters .") && has(p, "&#1042;"));
    CHECK(has(p, "<a href=\"http://x.org/%22%3E%3Cb\">"));        /* it cannot get out of its quotes */
    CHECK(has(p, "<a href=\"/read?a=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FA_%26_B%2F&amp;k=x1\">Only the text</a>"));
    CHECK(has(p, "<a href=\"/?q=a&p=2\">Next Page") && !has(p, "options") && !has(p, "/more"));
    CHECK(!page("<h1>Something else</h1>", 23, sizeof out)[0]);
    CHECK(!page("name=\"q\" value=\"x\">", 20, sizeof out)[0]);
    for (int n = 0; n < (int)sizeof answer; n++) page(answer, n, sizeof out);
    for (int max = 1; max < 2000; max += 7) page(answer, sizeof answer - 1, max);
    unsigned r = 1;
    static char wild[sizeof answer];
    for (int k = 0; k < 20000; k++) {
        memcpy(wild, answer, sizeof answer);
        for (int i = 0; i < 6; i++) { r = r * 1103515245u + 12345u; wild[(r >> 8) % (sizeof answer - 1)] = "<>\"&%a/"[(r >> 4) % 7]; }
        char* copy = malloc(sizeof answer - 1);
        memcpy(copy, wild, sizeof answer - 1);
        int n = search_page(copy, sizeof answer - 1, out, sizeof out);
        free(copy);
        if (n < 0 || n >= (int)sizeof out) { CHECK(0); break; }
    }
    if (failed) return 1;
    printf("PASS search (%d checks)\n", checks);
    return 0;
}
