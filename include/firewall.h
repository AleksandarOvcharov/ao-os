#ifndef FIREWALL_H
#define FIREWALL_H

/* Which connections, datagrams and pings may come in and go out (kernel/net/firewall/).
 *
 * The rules are the lines of /etc/firewall.cfg. The first that fits decides; without one it is allowed:
 *
 *   allow|deny in|out [tcp|udp|ping] [port N[-M]] [from|to ADDRESS[/BITS]]
 *
 * The port is ours for what comes in, and the other side's for what goes out. Answers to what went out
 * always come in. What finds and gives addresses (ARP, NDP, DHCP) is not asked about. */

#include <stdint.h>

#define FIREWALL_RULES 32
#define FIREWALL_LINE  96       /* a rule written out, with its end */

/* Reads the file again. 0, or the number of the line that is wrong, or -1 if it cannot be read:
 * then nothing comes in, until it is right. */
int firewall_load(void);
/* Puts a rule at this place, 1 being the first, and saves. 0, or what is wrong with it. */
const char* firewall_add(int place, const char* rule);
const char* firewall_remove(int place);
/* The n-th rule and how often it decided. 0 = there are fewer; for 0, how often none did. */
int firewall_rule(int n, char line[FIREWALL_LINE], uint32_t* used);
int firewall_broken(void);

#endif
