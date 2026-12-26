#ifndef TCP_INTERNAL_H
#define TCP_INTERNAL_H

/* Private to kernel/net/transport/tcp/.
 *
 *   conn.c    connection table, open and close
 *   listen.c  listening ports, incoming connections, accept
 *   input.c   segment reception and the state machine
 *   output.c  building segments, ACK and RST
 *   write.c   sliding-window sender
 *   work.c    what goes on while nobody waits: connecting, sending what is queued, closing
 *   read.c    receive buffer
 *   owner.c   which process owns what
 *   shell.c   single-connection API of the tcp-* commands, status text */

#include "net_internal.h"
#include "string.h"

#define TCP_FLAG_FIN 0x01
#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_PSH 0x08
#define TCP_FLAG_ACK 0x10

#define TCP_MAX_CONNS 64
#define TCP_MAX_LISTENERS 4
#define TCP_BACKLOG   8        /* connections a listener may hold before accept */
#define TCP_RX_SIZE   8192
#define TCP_TX_SIZE   8192
#define TCP_MSS       1460
/* shortcut: IPv6 packets stay below the 1280 bytes that every path carries, so nobody has to find out how much
 * fits; listen to "packet too big" to send more in each. */
#define TCP_MSS6      1220
typedef enum {
    TCP_CLOSED = 0,
    TCP_SYN_SENT,
    TCP_SYN_RCVD,
    TCP_ESTABLISHED,
    TCP_FIN_WAIT_1,
    TCP_FIN_WAIT_2,
    TCP_CLOSE_WAIT,
    TCP_CLOSING,
    TCP_LAST_ACK
} tcp_state_t;

/* A piece of the stream on its way: write.c */
typedef struct {
    const uint8_t* bytes;
    uint32_t base, end;          /* sequence numbers of the first byte and after the last */
    uint32_t acked;              /* snd_una as last seen here */
    uint32_t cwnd, ssthresh;
    uint32_t recover;            /* no second fast retransmit before this */
    uint32_t rto, deadline;
    int timeouts;
} tcp_sender_t;

typedef struct {
    int in_use;
    tcp_state_t state;
    uint64_t owner;              /* process that may use it; 0 = the kernel */
    int listener;                /* waiting to be accepted on this one, else -1 */
    uint32_t created;            /* tick of the incoming SYN */
    uint16_t local_port, remote_port;
    net_addr_t local, remote;
    uint32_t iss, snd_wnd;
    volatile uint32_t snd_una;   /* oldest unacknowledged byte */
    uint32_t snd_nxt;            /* next byte to (re)send */
    uint32_t snd_max;            /* highest byte ever sent, plus one */
    volatile int dup_acks;
    uint32_t rcv_nxt;
    uint16_t mss;
    uint32_t cwnd, ssthresh;     /* what the way carried when the last piece had arrived, */
    uint32_t sent;               /* and the tick of that */
    int fin_received;
    int reset;
    uint8_t* rx;                 /* TCP_RX_SIZE bytes, a ring */
    uint32_t rx_head, rx_tail, rx_count;

    /* work.c */
    int connecting, queued, closing;
    int writing;                 /* a thread is in net_tcp_write(): one at a time */
    int error;                   /* NET_TCP_ERR_*: why it did not open */
    int tries, max_tries;        /* requests to connect, sent and to be sent */
    uint32_t next;               /* tick of the next one, or of the next FIN */
    uint32_t give_up;            /* closing: tick at which nobody waits for the peer any more */
    int asked;                   /* how often for the address of the next hop, without an answer */
    uint32_t ask_next;
    tcp_sender_t send;           /* of what is in tx */
    uint8_t* tx;                 /* TCP_TX_SIZE bytes */
} tcp_conn_t;

typedef struct {
    int in_use;
    uint16_t port;
    uint64_t owner;
} tcp_listener_t;

extern tcp_conn_t tcp_conns[TCP_MAX_CONNS];
extern tcp_listener_t tcp_listeners[TCP_MAX_LISTENERS];

static inline int seq_lt(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }
static inline int seq_le(uint32_t a, uint32_t b) { return (int32_t)(a - b) <= 0; }

tcp_conn_t* tcp_get(int h);
int  tcp_alloc(uint64_t owner);              /* a free, zeroed slot or -1 */
void tcp_free(tcp_conn_t* c);
void tcp_abort(tcp_conn_t* c);               /* RST, without waiting */
void tcp_fail(tcp_conn_t* c, int error);     /* over; its program still has to release it */
void tcp_send_begin(const tcp_conn_t* c, tcp_sender_t* s, const uint8_t* bytes, uint32_t len);
int  tcp_send_step(tcp_conn_t* c, tcp_sender_t* s);     /* 1 = goes on, 0 = all of it has arrived, -1 = failed */
int tcp_reachable(tcp_conn_t* c);       /* is the address of the next hop known? Sending would wait for it */
void tcp_work(tcp_conn_t* c);                /* never waits; with interrupts off */
static inline uint16_t tcp_mss(net_addr_t remote) { return net_is_v4(remote) ? TCP_MSS : TCP_MSS6; }
uint16_t tcp_parse_mss(const uint8_t* tcp, uint8_t off, uint16_t most);
int  tcp_listen_input(const uint8_t* tcp, uint8_t off, net_addr_t src, net_addr_t dst, uint16_t sport, uint16_t dport);
int  tcp_send_seg(tcp_conn_t* c, uint8_t flags, uint32_t seq, const void* payload, uint16_t plen);
void tcp_send_ack(tcp_conn_t* c);
void tcp_send_rst_for(net_addr_t src, net_addr_t dst, uint16_t sport, uint16_t dport,
                      uint32_t seg_seq, uint32_t seg_ack, uint8_t flags, uint32_t seg_len);

#endif
