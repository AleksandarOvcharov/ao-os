/* Cookies: what a server asks to be told again, which is how it knows who has logged in. They are kept until
 * the browser is closed, and are not written to the disk: whoever has them can use the account. */
#include "net.h"
#include "http_parse.h"

#define COOKIES   64
#define PER_SITE  20                    /* so that one site cannot push out the others' */
#define TEXT      4096                  /* name=value */
#define PATH      128

enum { LAX, STRICT, NONE };             /* SameSite */
typedef struct {
    char text[TEXT];                    /* empty: this place is free */
    char host[HOST_MAX], path[PATH];
    int name;                           /* the length of the name */
    int only_host, secure, same_site;
    int until;                          /* 0: as long as the browser is open */
    int order;                          /* larger: newer */
} cookie_t;
static cookie_t cookies[COOKIES];

typedef struct { char host[HOST_MAX], path[URL_MAX]; int secure; } place_t;

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int split(const char* url, place_t* p) {
    uint16_t port;
    p->secure = 0;
    if (parse_url(url, &p->secure, p->host, &port, p->path, sizeof p->path) != 0) return -1;
    for (char* c = p->host; *c; c++) *c = lower(*c);
    int n = 0;
    while (p->path[n] && p->path[n] != '?') n++;
    p->path[n] = '\0';
    return 0;
}

static int is_number(const char* host) {
    if (*host == '[') return 1;
    for (; *host; host++) if (*host != '.' && (*host < '0' || *host > '9')) return 0;
    return 1;
}

/* Is host this domain or something below it? */
static int is_in(const char* host, const char* domain) {
    int h = (int)ao_strlen(host), d = (int)ao_strlen(domain);
    if (h < d || ao_strcmp(host + h - d, domain) != 0) return 0;
    return h == d || (host[h - d - 1] == '.' && !is_number(host));
}

/* The part of host that somebody has registered: example.com, example.co.uk. All of it if there is none, as for "com".
 * shortcut: knows only the usual names under a country's; the public suffix list if sites that share a domain (github.io) matter. */
static const char* site_of(const char* host) {
    static const char* const shared[] = { "co", "com", "net", "org", "edu", "gov", "ac" };
    const char *dots[3] = { 0, 0, 0 };                  /* the last one first */
    if (is_number(host)) return host;
    for (const char* p = host; *p; p++) if (*p == '.') { dots[2] = dots[1]; dots[1] = dots[0]; dots[0] = p; }
    if (!dots[1]) {
        dots[1] = host - 1;                             /* two names or one */
        if (!dots[0]) return host;
    }
    int second = (int)(dots[0] - dots[1]) - 1;
    if (ao_strlen(dots[0] + 1) == 2)
        for (unsigned i = 0; i < sizeof shared / sizeof shared[0]; i++) {
            int k = 0;
            while (k < second && shared[i][k] == dots[1][1 + k]) k++;
            if (k == second && !shared[i][k]) return dots[1] < host || !dots[2] ? host : dots[2] + 1;
        }
    return dots[1] + 1;
}

/* May a cookie be for all of this domain? Not for "com" or "co.uk". */
static int is_shared(const char* domain) {
    const char* site = site_of(domain);
    int dots = 0;
    for (const char* p = site; *p; p++) dots += *p == '.';
    if (!dots) return 1;
    if (dots > 1) return 0;
    char below[HOST_MAX + 2] = "x.";                    /* if x.domain is somebody's own, the domain is nobody's */
    ao_strcpy(below + 2, site);
    return site_of(below) == below;
}

static int path_fits(const char* path, const char* of) {
    int n = 0;
    while (of[n] && of[n] == path[n]) n++;
    return !of[n] && (of[n - 1] == '/' || !path[n] || path[n] == '/');
}

static int same_name(const cookie_t* a, const cookie_t* b) {
    if (a->name != b->name) return 0;
    for (int i = 0; i < a->name; i++) if (a->text[i] != b->text[i]) return 0;
    return 1;
}

/* A year in "Thu, 01 Jan 1970 00:00:00 GMT" that is over, which is how servers take a cookie back.
 * shortcut: programs cannot ask for the date, so a date of this year counts as still to come. */
static int is_past(const char* date) {
    int digits = 0, year = 0;
    for (; ; date++) {
        if (*date >= '0' && *date <= '9') { year = digits ? year * 10 + *date - '0' : *date - '0'; if (++digits > 4) return 0; continue; }
        if (digits == 4) return year < 2026;
        digits = 0;
        if (!*date) return 0;
    }
}

void cookies_set(const char* url, const char* line, int now) {
    static cookie_t c;
    static place_t from;
    static int order;
    int n = 0, gone = 0, aged = 0;
    if (split(url, &from) != 0) return;
    ao_memset(&c, 0, sizeof c);
    c.name = -1;
    while (*line == ' ' || *line == '\t') line++;
    for (; *line && *line != ';'; line++) {
        if ((unsigned char)*line < ' ' || *line == 0x7F || n == TEXT - 1) return;
        if (*line == '=' && c.name < 0) {
            while (n && c.text[n - 1] == ' ') n--;
            c.name = n;
            c.text[n++] = '=';
            while (line[1] == ' ') line++;
        }
        else c.text[n++] = *line;
    }
    while (n > c.name + 1 && c.text[n - 1] == ' ') n--;
    c.text[n] = '\0';
    if (c.name <= 0) return;

    ao_strcpy(c.host, from.host);
    c.only_host = 1;
    int end = 0;                                        /* without a path of its own: the folder of the page */
    for (int i = 0; from.path[i]; i++) if (from.path[i] == '/') end = i;
    if (!end) end = 1;
    if (end >= PATH) return;
    ao_memcpy(c.path, from.path, (unsigned)end);

    while (*line == ';') {
        line++;
        while (*line == ' ') line++;
        const char* value = line;
        while (*value && *value != '=' && *value != ';') value++;
        if (*value == '=') value++;
        while (*value == ' ') value++;
        int len = 0;
        while (value[len] && value[len] != ';') len++;
        while (len && value[len - 1] == ' ') len--;
        if (icmp_prefix(line, "domain=")) {
            char domain[HOST_MAX];
            if (*value == '.') { value++; len--; }
            if (len >= HOST_MAX) return;
            if (len > 0) {
                for (int i = 0; i < len; i++) domain[i] = lower(value[i]);
                domain[len] = '\0';
                if (!is_in(from.host, domain)) return;
                if (is_shared(domain) && ao_strcmp(domain, from.host) != 0) return;
                c.only_host = is_shared(domain);
                ao_strcpy(c.host, domain);
            }
        }
        else if (icmp_prefix(line, "path=")) {
            if (len >= PATH) return;
            if (*value == '/') { ao_memcpy(c.path, value, (unsigned)len); c.path[len] = '\0'; }
        }
        else if (icmp_prefix(line, "max-age=")) {       /* counts more than the date */
            int age = 0;
            for (int i = 0; i < len && value[i] >= '0' && value[i] <= '9' && age < 100000000; i++) age = age * 10 + value[i] - '0';
            aged = 1;
            gone = age == 0;
            c.until = now + age;
        }
        else if (icmp_prefix(line, "expires=")) { if (!aged) gone = is_past(value); }
        else if (icmp_prefix(line, "samesite=")) c.same_site = icmp_prefix(value, "strict") ? STRICT : icmp_prefix(value, "none") ? NONE : LAX;
        else if (icmp_prefix(line, "secure") && (!line[6] || line[6] == ';' || line[6] == ' ')) c.secure = 1;
        while (*line && *line != ';') line++;
    }
    if (c.secure && !from.secure) return;
    if (c.same_site == NONE && !c.secure) c.same_site = LAX;
    if (icmp_prefix(c.text, "__secure-") && !c.secure) return;
    if (icmp_prefix(c.text, "__host-") && (!c.secure || !c.only_host || ao_strcmp(c.path, "/") != 0)) return;

    int at = -1, spare = -1, oldest = 0, count = 0, own = -1;
    for (int i = 0; i < COOKIES; i++) {
        cookie_t* o = &cookies[i];
        if (o->text[0] && o->until && o->until <= now) o->text[0] = '\0';
        if (!o->text[0]) { spare = i; continue; }
        if (o->secure && !from.secure && same_name(o, &c) && (is_in(o->host, c.host) || is_in(c.host, o->host))) return;    /* somebody on the way could have written this one */
        if (same_name(o, &c) && ao_strcmp(o->host, c.host) == 0 && o->only_host == c.only_host && ao_strcmp(o->path, c.path) == 0) at = i;
        if (o->order < cookies[oldest].order) oldest = i;
        if (ao_strcmp(site_of(o->host), site_of(c.host)) == 0) { count++; if (own < 0 || o->order < cookies[own].order) own = i; }
    }
    if (gone) { if (at >= 0) cookies[at].text[0] = '\0'; return; }
    c.order = at >= 0 ? cookies[at].order : ++order;
    if (at < 0) at = count >= PER_SITE ? own : spare >= 0 ? spare : oldest;
    ao_memcpy(&cookies[at], &c, sizeof c);
}

int cookies_for(const char* url, const char* from, int post, int now, char* out, int max) {
    static place_t to, page;
    int n = 0, foreign = 0;
    out[0] = '\0';
    if (split(url, &to) != 0) return 0;
    if (from[0]) foreign = split(from, &page) != 0 || ao_strcmp(site_of(page.host), site_of(to.host)) != 0;
    int sorted[COOKIES];                                /* the longest path first, then the oldest */
    for (int i = 0; i < COOKIES; i++) {
        int k = i, len = (int)ao_strlen(cookies[i].path);
        for (; k > 0; k--) {
            const cookie_t* before = &cookies[sorted[k - 1]];
            int other = (int)ao_strlen(before->path);
            if (other > len || (other == len && before->order < cookies[i].order)) break;
            sorted[k] = sorted[k - 1];
        }
        sorted[k] = i;
    }
    for (int i = 0; i < COOKIES; i++) {
        const cookie_t* c = &cookies[sorted[i]];
        if (!c->text[0] || (c->until && c->until <= now) || (c->secure && !to.secure)) continue;
        if (c->only_host ? ao_strcmp(to.host, c->host) != 0 : !is_in(to.host, c->host)) continue;
        if (!path_fits(to.path, c->path)) continue;
        if (foreign && (c->same_site == STRICT || (c->same_site == LAX && post))) continue; /* another site must not act for who is logged in */
        int size = (int)ao_strlen(c->text);
        if (n + size + 3 > max) continue;
        if (n) { out[n++] = ';'; out[n++] = ' '; }
        ao_strcpy(out + n, c->text);
        n += size;
    }
    return n;
}
