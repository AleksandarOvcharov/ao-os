/* /etc/network.cfg, and changing the settings. Under the lock of the file system, so one at a time;
 * not while they are applied, which can take seconds. */
#include "config_internal.h"
#include "fs.h"

#define CONFIG_FILE "/etc/network.cfg"

net_settings_t net_settings;

static char text[1024];
static net_settings_t next;         /* the new ones, until they are complete */
static int wrong;

static const char* take(const char* line) { return settings_parse(line, &next); }

static void load(net_settings_t* old) {
    fs_lock();
    *old = net_settings;
    memset(&next, 0, sizeof next);
    wrong = net_read_lines(CONFIG_FILE, text, sizeof text, take);
    if (!wrong) net_settings = next;
    fs_unlock();
}

void net_start(void) {
    net_settings_t old;
    load(&old);
    settings_apply(0);
}

int net_settings_reload(void) {
    net_settings_t old;
    load(&old);
    if (!wrong) settings_apply(&old);
    return wrong;
}

const char* net_settings_change(const char* line) {
    fs_lock();
    net_settings_t old = next = net_settings;
    const char* why = wrong ? CONFIG_FILE " is wrong: put it right first, then netconf reload" : settings_parse(line, &next);
    int saved = 0;
    if (!why) {
        net_settings = next;
        settings_print(&next, text, sizeof text);
        saved = fs_create(CONFIG_FILE, text, (uint32_t)strlen(text)) == 0;
    }
    fs_unlock();
    if (why) return why;
    why = settings_apply(&old);
    return saved ? why : "it holds until the computer is restarted: " CONFIG_FILE " could not be written";
}

int net_settings_wrong(void) { return wrong; }
int net_ip_fixed(void) { return net_settings.ip != 0; }
int net_dns_fixed(net_addr_t* out) {
    *out = net_settings.dns;
    return !net_addr_none(net_settings.dns);
}
