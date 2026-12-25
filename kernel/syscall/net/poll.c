/* Waiting until one of several sockets has something to do. */
#include "sockets.h"
#include "timer.h"

#define SPIN_TICKS 2            /* what is quick is answered at once; after that others may have the processor */

static int state(int sock, uint64_t pid) {
    if (sock < 0) return 0;     /* an empty place in the list */
    if (!sock_owned(sock, pid)) return AO_POLL_ERR;
    if (sock_is_tls(sock)) return tls_ready(sock - SOCK_TLS);
    if (sock >= SOCK_UDP) return net_udp_ready(sock - SOCK_UDP);
    if (sock >= SOCK_LISTENER) return net_tcp_listener_ready(sock - SOCK_LISTENER);
    return net_tcp_ready(sock);
}

_Static_assert(AO_POLL_IN == NET_READY_IN && AO_POLL_OUT == NET_READY_OUT && AO_POLL_ERR == NET_READY_ERR, "the same bits");

/* How many are ready, 0 = none within the time. */
int sys_poll(uint64_t list_addr, uint32_t n, uint32_t timeout_ticks) {
    ao_poll_t list[AO_POLL_MAX];
    uint64_t pid = sock_pid();
    if (!pid || !n || n > AO_POLL_MAX || !user_out_ok(list_addr, n * sizeof list[0])) return SOCK_ERR;
    memcpy(list, (const void*)(uintptr_t)list_addr, n * sizeof list[0]);

    uint32_t start = timer_get_ticks(), slice;
    int ready;
    for (;;) {
        slice = sock_slice(start, timeout_ticks);
        net_poll();
        ready = 0;
        for (uint32_t i = 0; i < n; i++) {
            list[i].ready = (uint16_t)(state(list[i].sock, pid) & (list[i].want | AO_POLL_ERR));
            ready += list[i].ready != 0;
        }
        if (ready || !slice) break;
        if (timer_get_ticks() - start >= SPIN_TICKS) process_sleep_ticks(1);
        else asm volatile("pause");
    }
    if (!user_out_ok(list_addr, n * sizeof list[0])) return SOCK_ERR;       /* another thread may have given it back */
    memcpy((void*)(uintptr_t)list_addr, list, n * sizeof list[0]);
    return ready;
}
