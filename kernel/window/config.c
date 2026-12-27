/* /etc/aode.cfg: "boot=0" or "boot=1", "color=RRGGBB", and "dark=0" or "dark=1" */
#include "window.h"
#include "fs.h"
#include "string.h"

#define CONFIG_FILE "/etc/aode.cfg"

aode_config_t aode_config = { 0, C_DESKTOP, 0 };

/* Six hex digits and nothing after them: 1 and the value. */
static int parse_color(const char* s, uint32_t* out) {
    uint32_t v = 0;
    for (int i = 0; i < 6; i++, s++) {
        char c = *s | 0x20;                     /* lower case; digits stay */
        if (*s >= '0' && *s <= '9') v = v << 4 | (uint32_t)(*s - '0');
        else if (c >= 'a' && c <= 'f') v = v << 4 | (uint32_t)(c - 'a' + 10);
        else return 0;
    }
    if (*s) return 0;
    *out = v;
    return 1;
}

static void parse_line(const char* line, aode_config_t* c) {
    if (strcmp(line, "boot=0") == 0) c->boot = 0;
    else if (strcmp(line, "boot=1") == 0) c->boot = 1;
    else if (strcmp(line, "dark=0") == 0) c->dark = 0;
    else if (strcmp(line, "dark=1") == 0) c->dark = 1;
    else if (strncmp(line, "color=", 6) == 0) parse_color(line + 6, &c->color);
}

void aode_config_load(void) {
    char text[512];
    aode_config_t c = { 0, C_DESKTOP, 0 };
    fs_lock();
    int n = fs_read_at(CONFIG_FILE, 0, text, sizeof text - 1);
    if (n != 0) {                               /* empty: a program is just writing it, keep what we have */
        if (n < 0) n = 0;
        text[n] = '\0';
        for (char* line = text, *p = text; line < text + n; line = ++p) {
            while (*p && *p != '\n' && *p != '\r') p++;
            *p = '\0';
            parse_line(line, &c);
        }
        aode_config = c;
    }
    fs_unlock();
}

int aode_config_save(void) {
    char text[] = "boot=0\ncolor=000000\ndark=0\n";
    if (aode_config.boot) text[5] = '1';
    if (aode_config.dark) text[25] = '1';
    for (int i = 0; i < 6; i++) text[13 + i] = "0123456789ABCDEF"[aode_config.color >> (20 - 4 * i) & 15];
    return fs_create(CONFIG_FILE, text, sizeof text - 1) == 0 ? 0 : -1;
}

int aode_dark(void) { return aode_config.dark; }

int aode_boot_wanted(void) {
    aode_config_load();
    return aode_config.boot;
}

int aode_set_boot(int on) {
    fs_lock();                                  /* the desktop has the file read every second */
    aode_config_load();
    aode_config.boot = on;
    int r = aode_config_save();
    fs_unlock();
    return r;
}
