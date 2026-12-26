/* What the network stack holds for a user process. */
#include "net_internal.h"
#include "smp.h"
#include "tls.h"

void net_release_owner(uint64_t owner, int graceful) {
    if (owner == 0) return;
    common_lock();
    tls_release_owner(owner, graceful);      /* close_notify while TCP still works */
    net_tcp_release_owner(TLS_TCP_OWNER(owner), graceful);
    net_tcp_release_owner(owner, graceful);
    udp_release_owner(owner);
    common_unlock();
}
