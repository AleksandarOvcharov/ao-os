#ifndef NETCONFIG_H
#define NETCONFIG_H

/* What the user wants the network to be (kernel/net/config/): the lines of /etc/network.cfg.
 *
 *   ip dhcp | ip ADDRESS/BITS [GATEWAY]
 *   dns auto | dns ADDRESS
 *   ip6 auto | ip6 off
 *
 * What is not said is dhcp or auto. What the network then really is: net_get_config(). */

#include "net.h"

/* After the file system is there: reads the file, and gets the addresses. */
void net_start(void);
/* Reads the file again and does what it says. 0, or the number of the line that is wrong, or -1 if it
 * cannot be read: then all stays as it is. */
int net_settings_reload(void);
/* One such line: does what it says and saves it. 0, or what is wrong. */
const char* net_settings_change(const char* line);
/* As net_settings_reload(), for the last time that the file was read. */
int net_settings_wrong(void);
int net_ip_fixed(void);
int net_dns_fixed(net_addr_t* out);         /* 0 = there is none */

#endif
