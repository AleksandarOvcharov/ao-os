/* Sessions that a server lets us take up again with a ticket (RFC 8446 4.6.1, RFC 5077): the next handshake
 * with it needs neither its certificate nor a signature.
 *
 * Every owner has its own. If they were shared, a program could tell from a quick handshake where another one
 * has been, and the server that both run on the same computer. They end with the program. */
#include "tls_internal.h"
#include "entropy.h"
#include "timer.h"

#define PER_OWNER 16            /* so that one program cannot push out all the others' */
#define PER_HOST  4
#define DAY       (86400u * TIMER_HZ)
#define WEEK      (7 * DAY)     /* RFC 8446: no ticket is used for longer */

tls_session_t tls_sessions[TLS_SESSIONS];

static void drop(tls_session_t* s) { memset(s, 0, sizeof(*s)); }

/* A ticket that comes over a resumed connection does not start a new week: after that the certificate is checked again. */
static void drop_old(uint32_t ticks, uint64_t now) {
    for (int i = 0; i < TLS_SESSIONS; i++) {
        tls_session_t* s = &tls_sessions[i];
        if (s->version && (ticks - s->received >= s->life || ticks - s->verified >= WEEK || now > s->not_after)) drop(s);
    }
}

static int same_host(const tls_session_t* a, const tls_session_t* b) {
    return a->owner == b->owner && a->port == b->port && strcmp(a->host, b->host) == 0;
}

void tls_session_take(tls_session_t* s) {
    uint64_t now = tls_now();
    uint64_t fl = arch_irq_save();
    uint32_t ticks = timer_get_ticks();
    tls_session_t* best = 0;
    drop_old(ticks, now);
    for (int i = 0; i < TLS_SESSIONS; i++) {
        tls_session_t* o = &tls_sessions[i];
        if (o->version && same_host(o, s) && (!best || ticks - o->received < ticks - best->received)) best = o;
    }
    if (best) { *s = *best; drop(best); }
    arch_irq_restore(fl);
}

void tls_session_keep(const tls_session_t* s, const uint8_t secret[48]) {
    uint64_t now = tls_now();
    uint64_t fl = arch_irq_save();
    uint32_t ticks = timer_get_ticks();
    tls_session_t *spare = 0, *any = 0, *own = 0, *host = 0;    /* the oldest of each */
    int owns = 0, hosts = 0;
    drop_old(ticks, now);
    for (int i = 0; i < TLS_SESSIONS; i++) {
        tls_session_t* o = &tls_sessions[i];
        if (!o->version) { spare = o; continue; }
        uint32_t age = ticks - o->received;
        if (!any || age > ticks - any->received) any = o;
        if (o->owner != s->owner) continue;
        owns++;
        if (!own || age > ticks - own->received) own = o;
        if (!same_host(o, s)) continue;
        hosts++;
        if (!host || age > ticks - host->received) host = o;
    }
    tls_session_t* place = hosts >= PER_HOST ? host : owns >= PER_OWNER ? own : spare ? spare : any;
    *place = *s;
    memcpy(place->secret, secret, sizeof(place->secret));
    arch_irq_restore(fl);
}

void tls_session_release_owner(uint64_t owner) {
    uint64_t fl = arch_irq_save();
    for (int i = 0; i < TLS_SESSIONS; i++)
        if (tls_sessions[i].owner == owner) drop(&tls_sessions[i]);
    arch_irq_restore(fl);
}

/* What both kinds say of a ticket. 0, or -1 if it cannot be kept. */
static int set_ticket(tls_session_t* s, uint32_t seconds, const uint8_t* ticket, uint32_t len) {
    s->ticket_len = 0;
    if (!seconds || !len || len > TLS_TICKET_MAX) return -1;
    s->life = seconds < 7 * 86400 ? seconds * TIMER_HZ : WEEK;
    s->received = timer_get_ticks();
    s->ticket_len = (uint16_t)len;
    memcpy(s->ticket, ticket, len);
    return 0;
}

void tls_ticket13(tls_session_t* s, const uint8_t* msg, uint32_t len) {
    reader_t r = { msg + 4, msg + len, 0 };
    uint32_t seconds = tls_number(&r, 4), age_add = tls_number(&r, 4);
    uint32_t nonce_len = tls_number(&r, 1);
    const uint8_t* nonce = tls_take(&r, nonce_len);
    uint32_t n = tls_number(&r, 2);
    const uint8_t* ticket = tls_take(&r, n);
    tls_take(&r, tls_number(&r, 2));                 /* extensions: only early data has one */
    if (r.bad || r.p != r.end || set_ticket(s, seconds, ticket, n)) return;
    s->age_add = age_add;
    uint8_t psk[48] = {0};
    tls_resumption_psk(s->secret, nonce, nonce_len, psk);
    tls_session_keep(s, psk);
    memset(psk, 0, sizeof(psk));
}

int tls_ticket12(tls_session_t* s, const uint8_t* msg, uint32_t len) {
    reader_t r = { msg + 4, msg + len, 0 };
    uint32_t seconds = tls_number(&r, 4), n = tls_number(&r, 2);
    const uint8_t* ticket = tls_take(&r, n);
    if (r.bad || r.p != r.end) return tls_fail("malformed NewSessionTicket");
    set_ticket(s, seconds ? seconds : 86400, ticket, n);    /* 0: the server does not say */
    return 0;
}
