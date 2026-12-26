/* What the sockets of user programs have in common. */
#include "sockets.h"
#include "ksignal.h"
#include "thread.h"
#include "timer.h"

#define KIND_MAX 64             /* sockets of one kind: the stack has no more of any (TCP_MAX_CONNS) */

static sock_times_t times[4][KIND_MAX];

uint64_t sock_pid(void) {
    process_t* p = process_get_current();
    return (p && p->is_user) ? p->pid : 0;
}

/* Before a call that may wait for a socket: 0, or -1 if another thread is in one that does not go with it.
 * None may close a socket under another; two may use one at once, but not with TLS, whose records have an order. */
int net_socket_use(int sock, int alone) {
    process_t *me = thread_current(), *list;
    int n = process_list(&list), taken = 0;
    uint64_t flags = process_table_lock();
    for (int i = 0; i < n; i++)
        taken |= (alone || sock_is_tls(sock)) && &list[i] != me && list[i].program == me->program && process_there(&list[i]) && list[i].state != PROC_TERMINATED && list[i].socket == sock + 1;
    if (!taken) me->socket = sock + 1;
    process_table_unlock(flags);
    return taken ? -1 : 0;
}

int sock_owned(int sock, uint64_t pid) {
    return pid && (net_tcp_owned(sock, pid) || net_tcp_listener_owned(sock - SOCK_LISTENER, pid) ||
                   net_udp_owned(sock - SOCK_UDP, pid) || tls_owned(sock - SOCK_TLS, pid));
}

sock_times_t* sock_times(int sock) { return &times[sock >> 8 & 3][sock % KIND_MAX]; }

int sock_opened(int sock) {
    int listens = sock >= SOCK_LISTENER && sock < SOCK_UDP;
    if (sock >= 0) *sock_times(sock) = (sock_times_t){ listens ? AO_FOREVER : RECV_TICKS, AO_FOREVER };
    return sock;
}

uint32_t sock_slice(uint32_t start, uint32_t limit) {
    uint32_t waited = timer_get_ticks() - start;
    if (signal_interrupted() || (limit != AO_FOREVER && waited >= limit)) return 0;
    return limit - waited < 10 ? limit - waited : 10;
}

int sys_sockoption(int sock, int option, uint32_t value) {
    if (!sock_owned(sock, sock_pid())) return SOCK_ERR;
    if (option == AO_RECV_TIMEOUT) sock_times(sock)->recv = value;
    else if (option == AO_SEND_TIMEOUT) sock_times(sock)->send = value;
    else return SOCK_ERR;
    return 0;
}

int sys_sockclose(int sock) {
    if (!sock_owned(sock, sock_pid())) return SOCK_ERR;
    if (sock_is_tls(sock)) tls_close(sock - SOCK_TLS);
    else if (sock >= SOCK_UDP) net_udp_close(sock - SOCK_UDP);
    else if (sock >= SOCK_LISTENER) net_tcp_unlisten(sock - SOCK_LISTENER);
    else net_tcp_release(sock);
    return 0;
}

void sys_net_exit(void) {
    if (process_get_current()->threads == 1) net_release_owner(sock_pid(), 1);
}
