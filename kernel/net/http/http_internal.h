#ifndef HTTP_INTERNAL_H
#define HTTP_INTERNAL_H

/* Private to kernel/net/http/. */

#include "net_internal.h"
#include "string.h"

#define HDR_MAX    2048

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

void body_feed(body_t* b, const uint8_t* d, uint32_t n);
int parse_url(const char* url, char* host, uint16_t* port, char* path);
int icmp_prefix(const char* line, const char* name);

#endif
