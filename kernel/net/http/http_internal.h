#ifndef HTTP_INTERNAL_H
#define HTTP_INTERNAL_H

/* Private to kernel/net/http/. */

#include "net_internal.h"
#include "string.h"

#define HDR_LINE   512       /* longer header lines are cut */
#define HDR_LIMIT  65536     /* all of them together */

#define HOST_MAX   96

#define PATH_MAX_  160

#define MAX_REDIRS 4

#define IDLE_TICKS 1000   /* give up after 10 s without data */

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
    net_http_sink_t sink;
    void* ctx;
    uint32_t delivered;
} body_t;

/* stream.c */
typedef struct { int secure; int tcp; } stream_t;
/* 0 or a NET_HTTP_ERR_* code. */
int stream_open(stream_t* s, int secure, const char* host, uint32_t ip, uint16_t port);
int stream_write(stream_t* s, const void* data, uint32_t len);      /* 0 or -1 */
/* >0 bytes, 0 = nothing yet, -1 = closed properly, -2 = cut off. */
int stream_read(stream_t* s, void* buf, uint32_t max, uint32_t timeout_ticks);
void stream_close(stream_t* s);

/* headers.c */
typedef struct {
    int status, done, bad;
    int chunked;
    int32_t content_length;          /* -1 = not given */
    char* location;
    int location_max, location_too_long;
    char line[HDR_LINE];
    int len, cut;
    uint32_t total;
} headers_t;
void headers_init(headers_t* h, char* location, int location_max);
/* Returns how many bytes belonged to the header block. */
uint32_t headers_feed(headers_t* h, const uint8_t* data, uint32_t n);

void body_feed(body_t* b, const uint8_t* d, uint32_t n);
/* *secure is the scheme to assume when the URL names none. */
int parse_url(const char* url, int* secure, char* host, uint16_t* port, char* path);
int icmp_prefix(const char* line, const char* name);

#endif
