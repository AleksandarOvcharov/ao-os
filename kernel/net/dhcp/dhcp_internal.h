#ifndef DHCP_INTERNAL_H
#define DHCP_INTERNAL_H

/* Private to kernel/net/dhcp/. */

#include "net_internal.h"
#include "string.h"
#include "klog.h"

#define DHCP_SERVER_PORT 67

#define DHCP_CLIENT_PORT 68

#define DHCP_MAGIC 0x63825363u

enum { DHCP_DISCOVER = 1, DHCP_OFFER = 2, DHCP_REQUEST = 3, DHCP_ACK = 5, DHCP_NAK = 6 };

typedef struct {
    uint32_t yiaddr, server, mask, router, dns;
    uint32_t lease, t1, t2;   /* seconds; 0 = not sent */
    uint8_t type;
} dhcp_reply_t;

#define LEASE_INFINITE 0xFFFFFFFFu

#define MIN_RETRY_S    4

#define DISCOVER_S     8

enum lease_state { L_NONE = 0, L_BOUND, L_RENEWING, L_REBINDING, L_SELECTING, L_REQUESTING };

uint16_t build(uint8_t* b, uint8_t type, uint32_t xid, uint32_t req_ip, uint32_t server);
int parse(const uint8_t* b, uint16_t len, uint32_t xid, dhcp_reply_t* out);
extern volatile int manual;
void close_sock(void);
void apply_ack(const dhcp_reply_t* ack, uint32_t server);

#endif
