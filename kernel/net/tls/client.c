/* The public TLS interface: the connection table and the turn-taking of
 * handshakes, which share their buffers. */
#include "tls_internal.h"
#include "net.h"
#include "pmm.h"
#include "entropy.h"
#include "process.h"
#include "timer.h"

#define HS_WAIT_TICKS 3000      /* 30 s for another handshake to finish */
#define NOTES         8

static tls_conn_t conns[TLS_MAX_CONNS];
/* shortcut: a buffer stays with its place in the table, so the most connections that were ever open at once keep
 * their memory, 36 KB each; give it back in forget() when nothing can still be reading there. */
#define BUFFER_PAGES ((TLS_RX_SIZE + TLS_TX_SIZE + PAGE_SIZE - 1) / PAGE_SIZE)
static uint8_t* buffers[TLS_MAX_CONNS];
tls_conn_t* tls_hs;             /* the connection shaking hands */
static int hs_busy;
static uint64_t hs_owner;

/* The last failure of each recent owner, for tls_error_for(). */
static struct { uint64_t owner; const char* why; } notes[NOTES];

static void note(uint64_t owner, const char* why) {
    notes[owner % NOTES].owner = owner;
    notes[owner % NOTES].why = why;
}

int tls_conn_fail(tls_conn_t* c, const char* why) {
    if (!c->error) c->error = why;
    note(c->owner, c->error);
    return -1;
}

int tls_fail(const char* why) { return tls_hs ? tls_conn_fail(tls_hs, why) : -1; }

const char* tls_error_for(uint64_t owner) {
    if (notes[owner % NOTES].owner == owner && notes[owner % NOTES].why) return notes[owner % NOTES].why;
    return "no error";
}

const char* tls_error(void) { return tls_error_for(0); }

int tls_owned(int h, uint64_t owner) {
    return h >= 0 && h < TLS_MAX_CONNS && conns[h].open && conns[h].owner == owner;
}

static void forget(tls_conn_t* c) {
    memset(buffers[c - conns], 0, TLS_RX_SIZE + TLS_TX_SIZE);       /* what was read is nobody's business */
    memset(c, 0, sizeof(*c));
}

/* A place in the table; -1 = all are taken, -2 = no memory. */
static int claim_slot(uint64_t owner) {
    int h = -1;
    uint64_t fl = arch_irq_save();
    for (int i = 0; i < TLS_MAX_CONNS && h < 0; i++) {
        if (conns[i].used) continue;
        if (!buffers[i]) buffers[i] = (uint8_t*)(uintptr_t)pmm_alloc_pages(BUFFER_PAGES);
        if (!buffers[i]) { h = -2; break; }
        conns[i].used = 1;
        conns[i].rx = buffers[i];
        conns[i].tx = buffers[i] + TLS_RX_SIZE;
        conns[i].owner = owner;
        h = i;
    }
    arch_irq_restore(fl);
    return h;
}

/* 0 once the handshake buffers are this caller's. */
static int take_turn(uint64_t owner) {
    uint32_t start = timer_get_ticks();
    for (;;) {
        uint64_t fl = arch_irq_save();
        int mine = !hs_busy;
        if (mine) { hs_busy = 1; hs_owner = owner; }
        arch_irq_restore(fl);
        if (mine) return 0;
        if (timer_get_ticks() - start >= HS_WAIT_TICKS) return -1;
        process_yield();                             /* whoever has the turn needs the processor */
    }
}

static void end_turn(void) {
    tls_hs = 0;
    hs_busy = 0;
}

int tls_open(const char* host, net_host_t* to, uint16_t port) { return tls_open_for(host, to, port, 0); }

int tls_open_for(const char* host, net_host_t* to, uint16_t port, uint64_t owner) {
    note(owner, 0);
    int h = claim_slot(owner);
    if (h < 0) { note(owner, h == -2 ? "not enough memory" : "too many TLS connections"); return -1; }
    tls_conn_t* c = &conns[h];
    /* Before the turn: a server that is not there would hold up everybody's handshakes for 15 s. */
    c->tcp = net_tcp_open_for(to, port, TLS_TCP_OWNER(owner));
    int ok = 0;
    if (c->tcp < 0) tls_conn_fail(c, "could not connect");
    else if (take_turn(owner)) tls_conn_fail(c, "TLS stayed busy with another handshake");
    else {
        tls_hs = c;
        ok = tls_handshake(host, port) == 0;
        end_turn();
    }
    if (!ok) {
        if (c->tcp >= 0) net_tcp_release(c->tcp);
        forget(c);
        return -1;
    }
    c->open = 1;
    return h;
}

int tls_write(int h, const void* data, uint32_t len) {
    if (h < 0 || h >= TLS_MAX_CONNS || !conns[h].open) return -1;
    tls_conn_t* c = &conns[h];
    if (c->finished == -2) return tls_conn_fail(c, "not connected");
    return tls_record_write(c, REC_DATA, data, len);
}

/* NewSessionTicket is kept for the next connection; KeyUpdate switches the keys. */
static int post_handshake(tls_conn_t* c, const uint8_t* p, uint32_t len) {
    while (len >= 4) {
        uint32_t n = 4 + (((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]);
        if (n > len) return 0;                       /* a long ticket split over records */
        /* 1.2 has no KeyUpdate; its HelloRequest (renegotiation) is ignored. */
        if (c->version == 0x0304 && p[0] == HS_KEY_UPDATE && n == 5) {
            tls_update_traffic(&c->in, c->suite);
            if (p[4] == 1) {                         /* and ours, if asked */
                static const uint8_t reply[5] = {24, 0, 0, 1, 0};
                if (tls_record_write(c, REC_HANDSHAKE, reply, sizeof(reply))) return -1;
                tls_update_traffic(&c->out, c->suite);
            }
        }
        if (c->version == 0x0304 && p[0] == HS_NEW_SESSION_TICKET) tls_ticket13(&c->session, p, n);
        p += n;
        len -= n;
    }
    return 0;
}

int tls_read(int h, void* out, uint32_t max, uint32_t timeout_ticks) {
    if (h < 0 || h >= TLS_MAX_CONNS || !conns[h].open) return -2;
    tls_conn_t* c = &conns[h];
    while (!c->pending_len) {
        if (c->finished) return c->finished;
        uint8_t type, *data;
        uint32_t len;
        int r = tls_record_read(c, &type, &data, &len, timeout_ticks);
        if (r == 0) return 0;
        if (r == -1) { tls_conn_fail(c, "connection cut off"); c->finished = -2; }
        else if (r < 0) c->finished = -2;
        else if (type == REC_DATA) { c->pending = data; c->pending_len = len; }
        else if (type == REC_HANDSHAKE) { if (post_handshake(c, data, len)) c->finished = -2; }
        else if (type == REC_ALERT && len == 2 && data[1] == 0) c->finished = -1;   /* close_notify */
        else { tls_conn_fail(c, "the server reported an error"); c->finished = -2; }
    }
    uint32_t n = c->pending_len < max ? c->pending_len : max;
    memcpy(out, c->pending, n);
    c->pending += n;
    c->pending_len -= n;
    return (int)n;
}

int tls_ready(int h) {
    if (h < 0 || h >= TLS_MAX_CONNS || !conns[h].open) return NET_READY_ERR;
    const tls_conn_t* c = &conns[h];
    if (c->pending_len) return NET_READY_IN | NET_READY_OUT;
    return c->finished == -2 ? NET_READY_IN | NET_READY_ERR : c->finished ? NET_READY_IN | NET_READY_OUT : net_tcp_ready(c->tcp);
}

void tls_close(int h) {
    if (h < 0 || h >= TLS_MAX_CONNS || !conns[h].open) return;
    tls_conn_t* c = &conns[h];
    if (c->finished != -2) {
        static const uint8_t bye[2] = {1, 0};        /* warning, close_notify */
        const char* keep = tls_error_for(c->owner);
        tls_record_write(c, REC_ALERT, bye, sizeof(bye));
        note(c->owner, c->error ? keep : 0);
    }
    net_tcp_release(c->tcp);
    forget(c);
}

void tls_release_owner(uint64_t owner, int graceful) {
    if (owner == 0) return;
    for (int i = 0; i < TLS_MAX_CONNS; i++) {
        if (!conns[i].used || conns[i].owner != owner) continue;
        if (graceful && conns[i].open) tls_close(i);
        else forget(&conns[i]);
    }
    tls_session_release_owner(owner);
    if (hs_busy && hs_owner == owner) end_turn();    /* killed during a handshake */
}
