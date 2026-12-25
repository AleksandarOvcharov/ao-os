#ifndef IP6_INTERNAL_H
#define IP6_INTERNAL_H

/* Private to kernel/net/ip6/.
 *
 *   ip6.c        building packets, checking and handing out what arrives
 *   addresses.c  our addresses: choosing one, the check that it is free, their time
 *   icmp6.c      errors, echo, and the groups we listen to (MLD)
 *   neighbour.c  neighbour solicitations and advertisements
 *   router.c     what routers announce: prefixes, DNS server */

#include "net_internal.h"
#include "string.h"

#define IP6_MOST 1460                /* payload of one Ethernet frame */

static inline int ip6_multicast(net_addr_t a) { return a.b[0] == 0xFF; }
static inline int ip6_link_local(net_addr_t a) { return a.b[0] == 0xFE && (a.b[1] & 0xC0) == 0x80; }

/* addresses.c */
int  ip6_slot(net_addr_t ip);                /* which of ours it is, free or not yet; -1 = none */
int  ip6_ours(net_addr_t dst);               /* ours, or a group we listen to */
net_addr_t ip6_group_of(net_addr_t ip);      /* where its neighbour solicitations go */
void ip6_taken(int slot);                    /* someone else has it: take another */
void ip6_prefix(net_addr_t prefix, int on_link, uint32_t preferred, uint32_t valid);

/* icmp6.c */
extern int mld_due;                          /* tell the switches our groups, within a second */
void icmp6_input(net_addr_t src, net_addr_t dst, uint8_t hops, const uint8_t* msg, uint16_t len);
int  icmp6_send(net_addr_t src, net_addr_t dst, uint8_t* msg, uint16_t len);     /* fills in the checksum */
void mld_report(void);

/* neighbour.c. These get checked messages, and only from this network. */
void nd_solicited(net_addr_t src, const uint8_t* msg, uint16_t len);
void nd_advertised(const uint8_t* msg, uint16_t len);
/* The first option of a kind from msg + at on, with room for size bytes, or 0. */
const uint8_t* nd_option(const uint8_t* msg, uint16_t len, uint16_t at, uint8_t kind, uint8_t size);

/* router.c */
void router_advertised(net_addr_t src, const uint8_t* msg, uint16_t len);
void router_start(void);
void router_second(void);

#endif
