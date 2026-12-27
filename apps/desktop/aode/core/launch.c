/* Starting a program from the desktop: in a window of its own, or in the terminal */
#include "ao.h"
#include "../wm/wm.h"
#include "aob.h"
#include "string.h"

/* "Not found: paint" for "/bin/paint.aob" */
static void not_found(const char* path) {
    char text[64] = "Not found: ";
    for (const char* p = path; *p; p++) if (*p == '/') path = p + 1;
    size_t len = strlen(path), n = strlen(text);
    if (len > 4 && strcmp(path + len - 4, ".aob") == 0) len -= 4;
    if (len > sizeof text - 1 - n) len = (size_t)utf8_cut(path, (int)(sizeof text - 1 - n));
    memcpy(text + n, path, len);
    text[n + len] = '\0';
    taskbar_say(text);
}

/* The first word of a command, which may be in quotes, without them. 0 if there is none that fits. */
static int first_word(const char* s, char* out, int size) {
    char end = *s == '"' ? *s++ : ' ';
    int n = 0;
    while (*s && *s != end && n < size - 1) out[n++] = *s++;
    out[n] = '\0';
    return n && (!*s || *s == end);
}

void aode_launch(const char* cmdline) {
    char name[256];
    aob_header_t h;
    if (!first_word(cmdline, name, sizeof name)) return;
    int file = ao_open(name), n = ao_read(file, (char*)&h, sizeof h);
    ao_close(file);
    if (n != (int)sizeof h || h.magic != AOB_MAGIC) { not_found(name); return; }
    if (h.flags & AOB_FLAG_WINDOW) {
        if (ao_spawn(cmdline) < 0) taskbar_say("No room for another program");
    } else if (terminal_run(cmdline) != 0) taskbar_say("No room for another terminal");
}
