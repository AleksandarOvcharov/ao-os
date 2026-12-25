#ifndef DNS_INTERNAL_H
#define DNS_INTERNAL_H

/* Private to kernel/net/dns/: message.c builds and reads messages, resolve.c asks. */

#include "net_internal.h"
#include "string.h"

#define DNS_QUERY_MAX (12 + 256 + 4)
enum { DNS_A = 1, DNS_AAAA = 28 };

/* The question for one kind of address. Its length, or -1: not a name. */
int build_query(uint8_t* q, uint16_t id, const char* name, uint16_t type);
/* 1 = an address, 0 = there is none, -1 = not the answer to this question. */
int parse_response(const uint8_t* b, int len, uint16_t id, uint16_t type, net_addr_t* ip, uint32_t* ttl);

#endif
