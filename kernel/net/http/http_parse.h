#ifndef HTTP_PARSE_H
#define HTTP_PARSE_H

/* What reads HTTP without a connection under it (url.c, headers.c, body.c): for the kernel's client and,
 * compiled into it, for the browser (apps/window/browser/). */

#include <stdint.h>

#define HDR_LINE   5120      /* longer header lines are cut; a cookie may have 4096 characters */
#define HDR_LIMIT  65536     /* all of them together */

#define HOST_MAX   96

enum { CS_SIZE, CS_DATA, CS_CRLF, CS_DONE };

typedef struct {
    int chunked;
    int32_t remaining;        /* identity body: bytes left, -1 = until close */
    int cs;                   /* chunk state */
    uint32_t chunk_left;
    uint32_t size_acc;
    int have_digit, in_ext;
    int done;
    int deliver;
    void (*sink)(void* ctx, const uint8_t* data, uint32_t len);
    void* ctx;
    uint32_t delivered;
} body_t;

typedef struct {
    int status, done, bad;
    int chunked;
    int32_t content_length;          /* -1 = not given */
    char type[32];                   /* Content-Type in small letters, without what follows a ';' */
    char* location;
    int location_max, location_too_long;
    void (*cookie)(const char* line);   /* gets each Set-Cookie, unless it was cut; 0 after headers_init */
    char line[HDR_LINE];
    int len, cut;
    uint32_t total;
} headers_t;
void headers_init(headers_t* h, char* location, int location_max);
/* Returns how many bytes belonged to the header block. */
uint32_t headers_feed(headers_t* h, const uint8_t* data, uint32_t n);

void body_feed(body_t* b, const uint8_t* d, uint32_t n);
/* 0, or -1: it is not one. *secure is the scheme to assume when the URL names none. host has room for HOST_MAX, path for path_max. */
int parse_url(const char* url, int* secure, char* host, uint16_t* port, char* path, int path_max);
int icmp_prefix(const char* line, const char* name);

#endif
