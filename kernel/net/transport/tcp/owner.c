/* Which process may use a connection or a listener, and what is left to
 * release when it ends. */
#include "tcp_internal.h"

int net_tcp_owned(int h, uint64_t owner) {
    const tcp_conn_t* c = tcp_get(h);
    return c && c->owner == owner && c->listener < 0;
}

int net_tcp_listener_owned(int l, uint64_t owner) {
    return l >= 0 && l < TCP_MAX_LISTENERS && tcp_listeners[l].in_use && tcp_listeners[l].owner == owner;
}

void net_tcp_release_owner(uint64_t owner, int graceful) {
    if (owner == 0) return;
    uint64_t fl = net_lock();
    for (int l = 0; l < TCP_MAX_LISTENERS; l++)
        if (net_tcp_listener_owned(l, owner)) net_tcp_unlisten(l);
    for (int h = 0; h < TCP_MAX_CONNS; h++) {
        if (!net_tcp_owned(h, owner)) continue;
        if (graceful) net_tcp_release(h);
        else tcp_abort(&tcp_conns[h]);
    }
    net_unlock(fl);
}
