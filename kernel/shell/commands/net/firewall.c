/* firewall: showing and changing what may come in and go out. */
#include "../commands_internal.h"
#include "firewall.h"

static void say_wrong(int line) {
    terminal_writestring("firewall: /etc/firewall.cfg ");
    if (line > 0) {
        terminal_writestring("is wrong in line ");
        put_u32((uint32_t)line);
    } else terminal_writestring("is wrong");
    terminal_writestring(": nothing comes in until it is right\n");
}

/* At boot, when the screen is the shell's: says what is wrong. */
void firewall_start(void) {
    int wrong = firewall_load();
    if (wrong) say_wrong(wrong);
}

static void show(void) {
    char line[FIREWALL_LINE];
    uint32_t used;
    if (firewall_broken()) { say_wrong(0); return; }
    for (int i = 1; firewall_rule(i, line, &used); i++) {
        if (i < 10) terminal_putchar(' ');
        put_u32((uint32_t)i);
        terminal_writestring("  ");
        terminal_writestring(line);
        for (size_t n = strlen(line); n < 50; n++) terminal_putchar(' ');
        terminal_writestring(" used ");
        put_u32(used);
        terminal_writestring("\n");
    }
    firewall_rule(0, line, &used);
    terminal_writestring("    everything else is allowed");
    for (int n = 26; n < 50; n++) terminal_putchar(' ');
    terminal_writestring(" used ");
    put_u32(used);
    terminal_writestring("\n");
}

/* A number at the start of *s, which then points behind it; 0 = there is none. */
static int place(const char** s) {
    int n = 0;
    while (**s >= '0' && **s <= '9' && n < 1000) n = n * 10 + *(*s)++ - '0';
    while (**s == ' ') (*s)++;
    return n;
}

void cmd_firewall(const char* args) {
    const char* wrong;
    if (!args || !*args) { show(); return; }
    int add = strncmp(args, "add ", 4) == 0, del = strncmp(args, "del ", 4) == 0;
    if (!add && !del && strcmp(args, "reload") != 0) {
        terminal_writestring("Usage: firewall                    show the rules; the first that fits decides\n"
                             "       firewall add [place] RULE   as the last one, or before that one\n"
                             "       firewall del <place>\n"
                             "       firewall reload             read /etc/firewall.cfg again\n"
                             "RULE:  allow|deny in|out [tcp|udp|ping] [port N[-M]] [from|to ADDRESS[/BITS]]\n");
        return;
    }
    if (only_root()) return;
    if (!add && !del) {
        firewall_start();
        show();
        return;
    }
    const char* rest = args + 4;
    int at = place(&rest);
    if (add && !at) {
        char line[FIREWALL_LINE];
        uint32_t used;
        for (at = 1; firewall_rule(at, line, &used); at++) {}
    }
    wrong = add ? firewall_add(at, rest) : *rest ? "a number comes after del" : firewall_remove(at);
    if (wrong) {
        terminal_writestring("firewall: ");
        terminal_writestring(wrong);
        terminal_writestring("\n");
    } else show();
}
