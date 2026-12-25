#ifndef CONFIG_INTERNAL_H
#define CONFIG_INTERNAL_H

/* Private to kernel/net/config/.
 *
 *   settings.c  a line as text and back
 *   file.c      /etc/network.cfg, and changing the settings
 *   apply.c     doing what they say */

#include "netconfig.h"
#include "net_internal.h"
#include "string.h"

typedef struct {
    uint32_t ip, mask, gateway;     /* ip 0 = from DHCP; gateway 0 = none */
    net_addr_t dns;                 /* none = from DHCP or the router */
    int no_ip6;
} net_settings_t;

extern net_settings_t net_settings;

/* 0, or what is wrong; then s is as it was. */
const char* settings_parse(const char* line, net_settings_t* s);
void settings_print(const net_settings_t* s, char* out, uint32_t max);

/* From `old` to net_settings; old 0 = at the start. It may wait some seconds for DHCP. 0, or what did not work. */
const char* settings_apply(const net_settings_t* old);

#endif
