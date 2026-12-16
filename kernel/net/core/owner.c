/* What the network stack holds for a user process. */
#include "net_internal.h"

void net_release_owner(uint64_t owner, int graceful) {
    net_tcp_release_owner(owner, graceful);
    udp_release_owner(owner);
}
