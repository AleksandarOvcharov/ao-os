/* /etc/firewall.cfg, and changing the rules. Under the lock of the file system, so one at a time. */
#include "firewall_internal.h"
#include "fs.h"

#define CONFIG_FILE "/etc/firewall.cfg"

static char text[4096];
static fw_rules_t next;         /* the new rules, until they are complete */

static void use_next(void) {
    uint64_t fl = net_irq_save();
    fw_rules = next;
    net_irq_restore(fl);
}

/* 0, or the number of the line that is wrong. */
static int parse(char* s) {
    for (int number = 1; *s; number++) {
        char* line = s;
        while (*s && *s != '\n') s++;
        if (*s) *s++ = '\0';
        size_t n = strlen(line);
        if (n && line[n - 1] == '\r') line[n - 1] = '\0';
        while (*line == ' ' || *line == '\t') line++;
        if (!*line || *line == '#') continue;
        if (next.n == FIREWALL_RULES || fw_parse(line, &next.rule[next.n])) return number;
        next.n++;
    }
    return 0;
}

int firewall_load(void) {
    fs_lock();
    memset(&next, 0, sizeof next);
    int wrong = 0, n = 0;
    if (fs_read_at(CONFIG_FILE, 0, 0, 0) == 0) {
        n = fs_read_at(CONFIG_FILE, 0, text, sizeof text);
        if (n < 0 || n == (int)sizeof text) wrong = -1;
        else {
            text[n] = '\0';
            wrong = (int)strlen(text) != n ? -1 : parse(text);
        }
    }
    next.broken = wrong != 0;
    use_next();
    fs_unlock();
    return wrong;
}

static const char* save(void) {
    uint32_t n = 0;
    for (int i = 0; i < next.n; i++) {
        char line[FIREWALL_LINE];
        fw_print(&next.rule[i], line);
        net_append_str(text, &n, sizeof text, line);
        net_append_str(text, &n, sizeof text, "\n");
    }
    use_next();
    return fs_create(CONFIG_FILE, text, n) == 0 ? 0 : "it holds until the computer is restarted: " CONFIG_FILE " could not be written";
}

static const char* change(int place, const fw_rule_t* add) {
    next = fw_rules;
    if (next.broken) return CONFIG_FILE " is wrong: put it right first, then firewall reload";
    if (place < 1 || place > next.n + (add != 0)) return "there is no such place";
    if (add && next.n == FIREWALL_RULES) return "there is no room for more rules";
    if (add) {
        for (int i = next.n++; i >= place; i--) next.rule[i] = next.rule[i - 1];
        next.rule[place - 1] = *add;
    } else {
        next.n--;
        for (int i = place - 1; i < next.n; i++) next.rule[i] = next.rule[i + 1];
    }
    return save();
}

const char* firewall_add(int place, const char* rule) {
    fw_rule_t r;
    const char* wrong = fw_parse(rule, &r);
    if (wrong) return wrong;
    fs_lock();
    wrong = change(place, &r);
    fs_unlock();
    return wrong;
}

const char* firewall_remove(int place) {
    fs_lock();
    const char* wrong = change(place, 0);
    fs_unlock();
    return wrong;
}

int firewall_rule(int n, char line[FIREWALL_LINE], uint32_t* used) {
    if (n < 0 || n > fw_rules.n) return 0;
    if (n) fw_print(&fw_rules.rule[n - 1], line);
    *used = n ? fw_rules.rule[n - 1].used : fw_rules.none_used;
    return 1;
}

int firewall_broken(void) { return fw_rules.broken; }
