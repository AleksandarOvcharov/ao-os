#ifndef HTTP_INTERNAL_H
#define HTTP_INTERNAL_H

/* Private to kernel/net/http/. */

#include "net_internal.h"
#include "http_parse.h"
#include "string.h"

#define PATH_MAX_  160

#define MAX_REDIRS 4

#define IDLE_TICKS 1000   /* give up after 10 s without data */

/* stream.c */
typedef struct { int secure; int tcp; } stream_t;
/* 0 or a NET_HTTP_ERR_* code. */
int stream_open(stream_t* s, int secure, const char* host, net_host_t* to, uint16_t port);
int stream_write(stream_t* s, const void* data, uint32_t len);      /* 0 or -1 */
/* >0 bytes, 0 = nothing yet, -1 = closed properly, -2 = cut off. */
int stream_read(stream_t* s, void* buf, uint32_t max, uint32_t timeout_ticks);
void stream_close(stream_t* s);

#endif
