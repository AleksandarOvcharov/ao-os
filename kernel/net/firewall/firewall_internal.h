#ifndef FIREWALL_INTERNAL_H
#define FIREWALL_INTERNAL_H

/* Private to kernel/net/firewall/.
 *
 *   filter.c  asks the rules, and remembers whose answers may come in
 *   rule.c    a rule as text and back
 *   file.c    /etc/firewall.cfg, and changing the rules */

#include "firewall.h"
#include "net_internal.h"
#include "string.h"

typedef struct {
    uint8_t deny, out;
    uint8_t what;               /* FW_* that it is about */
    int bits;                   /* of the address that must be the same; -1 = any address */
    net_addr_t addr;
    uint16_t first, last;       /* ports; 0 = any */
    uint32_t used;
} fw_rule_t;

typedef struct {
    int n;
    int broken;                 /* the file is wrong: nothing comes in */
    uint32_t none_used;
    fw_rule_t rule[FIREWALL_RULES];
} fw_rules_t;

extern fw_rules_t fw_rules;     /* the network card's interrupt reads them */

/* 0, or what is wrong. */
const char* fw_parse(const char* text, fw_rule_t* out);
void fw_print(const fw_rule_t* r, char out[FIREWALL_LINE]);

#endif
