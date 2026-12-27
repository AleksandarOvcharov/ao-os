/* The connection table, active open and closing. */
#include "tcp_internal.h"
#include "pmm.h"

#define BUFFER_PAGES ((TCP_RX_SIZE + TCP_TX_SIZE) / PAGE_SIZE)

tcp_conn_t tcp_conns[TCP_MAX_CONNS];
/* shortcut: a buffer stays with its place in the table, so the most connections that were ever open at once keep
 * their memory, 16 KB each; give it back in tcp_free() when nothing can still be reading there. */
static uint8_t* tcp_buffers[TCP_MAX_CONNS];

tcp_conn_t* tcp_get(int h) {
    if (h < 0 || h >= TCP_MAX_CONNS || !tcp_conns[h].in_use) return 0;
    return &tcp_conns[h];
}

int tcp_alloc(uint64_t owner) {
    int h = -1;
    uint64_t fl = net_lock();
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        if (tcp_conns[i].in_use) continue;
        if (!tcp_buffers[i]) tcp_buffers[i] = (uint8_t*)(uintptr_t)pmm_alloc_pages(BUFFER_PAGES);
        if (!tcp_buffers[i]) break;
        memset(&tcp_conns[i], 0, sizeof(tcp_conns[i]));
        tcp_conns[i].in_use = 1;
        tcp_conns[i].owner = owner;
        tcp_conns[i].listener = -1;
        tcp_conns[i].rx = tcp_buffers[i];
        tcp_conns[i].tx = tcp_buffers[i] + TCP_RX_SIZE;
        h = i;
        break;
    }
    net_unlock(fl);
    return h;
}

void tcp_free(tcp_conn_t* c) {
    c->in_use = 0;
    c->state = TCP_CLOSED;
}

static int start(net_addr_t ip, uint16_t port, uint64_t owner, int tries) {
    net_addr_t local;
    if (!net_source(ip, &local)) return NET_TCP_ERR_ROUTE;
    if (!fw_out(FW_TCP, ip, port)) return NET_TCP_ERR_DENIED;

    uint64_t fl = net_lock();
    int h = tcp_alloc(owner);
    if (h < 0) { net_unlock(fl); return NET_TCP_ERR_NO_SLOT; }

    tcp_conn_t* c = &tcp_conns[h];
    c->remote = ip;
    c->local = local;
    c->remote_port = port;
    for (;;) {                                   /* pick an unused ephemeral port */
        uint16_t p = (uint16_t)(49152 + (net_rand32() % 16000));
        int clash = 0;
        for (int i = 0; i < TCP_MAX_CONNS; i++)
            if (i != h && tcp_conns[i].in_use && tcp_conns[i].local_port == p) clash = 1;
        if (!clash) { c->local_port = p; break; }
    }
    c->iss = net_rand32();
    c->snd_una = c->iss;
    c->snd_nxt = c->iss + 1;
    c->snd_max = c->snd_nxt;
    c->mss = 536;
    c->state = TCP_SYN_SENT;
    c->max_tries = tries;
    c->next = timer_get_ticks();
    c->connecting = 1;
    tcp_work(c);
    net_unlock(fl);
    return h;
}

int net_tcp_start(net_addr_t ip, uint16_t port, uint64_t owner) {
    if (net_status.driver == NET_DRIVER_NONE) return NET_TCP_ERR_NO_NIC;
    return start(ip, port, owner, 4);
}

static int open_one(net_addr_t ip, uint16_t port, uint64_t owner, int tries) {
    int h = start(ip, port, owner, tries);
    if (h < 0) return h;
    tcp_conn_t* c = &tcp_conns[h];
    while (c->state == TCP_SYN_SENT) {
        net_poll();
        uint64_t fl = net_lock();
        tcp_work(c);
        net_unlock(fl);
        asm volatile("pause");
    }
    uint64_t fl = net_lock();
    int error = !c->reset ? 0 : c->error ? c->error : NET_TCP_ERR_REFUSED;      /* it may have been closed again by now */
    if (error) tcp_free(c);
    net_unlock(fl);
    return error ? error : h;
}

int net_tcp_open(net_host_t* to, uint16_t port) { return net_tcp_open_for(to, port, 0); }

int net_tcp_open_for(net_host_t* to, uint16_t port, uint64_t owner) {
    if (net_status.driver == NET_DRIVER_NONE) return NET_TCP_ERR_NO_NIC;
    net_poll();
    int r = NET_TCP_ERR_ROUTE;
    for (int i = 0; i < to->n; i++) {
        /* 3 s if there is another address to try, 15 s for the last. */
        r = open_one(to->a[i], port, owner, i + 1 < to->n ? 2 : 4);
        if (r >= 0) { to->a[0] = to->a[i]; return r; }
    }
    return r;
}

/* Returns at once: work.c sends what is queued and says goodbye. */
void net_tcp_release(int h) {
    tcp_conn_t* c = tcp_get(h);
    if (!c) return;
    uint64_t fl = net_lock();
    c->owner = 0;
    c->closing = 1;
    tcp_work(c);
    net_unlock(fl);
}

/* Used when nobody can wait: a killed process, a listener going away. */
void tcp_abort(tcp_conn_t* c) {
    if (c->state != TCP_CLOSED && c->state != TCP_SYN_SENT &&
        neigh_cached_or_request(net_next_hop(c->remote)))
        tcp_send_seg(c, TCP_FLAG_RST | TCP_FLAG_ACK, c->snd_nxt, 0, 0);
    tcp_free(c);
}
