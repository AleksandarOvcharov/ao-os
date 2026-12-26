/* Asking for a name and a password. */
#include "user.h"
#include "utf8.h"
#include "fs.h"
#include "keyboard.h"
#include "ksignal.h"
#include "process.h"
#include "shell.h"
#include "string.h"
#include "terminal.h"
#include "timer.h"

int ask_line(const char* question, char* out, int max, int hidden) {
    int n = 0;
    terminal_writestring(question);
    for (;;) {
        int c = keyboard_getchar();
        if (!c) {
            if (terminal_current()->shell.closing) return -1;
            signal_interrupted();
            process_idle();
        } else if (c == '\n') break;
        else if (c == '\b') {
            if (n) n -= utf8_before(out, n);
            else continue;
            if (!hidden) terminal_backspace();
        } else if (utf8_is_text((uint32_t)c)) {
            char text[UTF8_MAX];
            int k = utf8_put((uint32_t)c, text);
            if (n + k >= max) continue;
            memcpy(out + n, text, (size_t)k);
            n += k;
            if (!hidden) terminal_write(text, (size_t)k);
        }
    }
    out[n] = '\0';
    terminal_writestring("\n");
    return 0;
}

void login(void) {
    char name[USER_NAME], password[128];
    process_t* p = process_get_current();
    if (!users_exist()) return;
    for (;;) {
        uint32_t user;
        if (ask_line("Login: ", name, sizeof name, 0) != 0 || !name[0] || ask_line("Password: ", password, sizeof password, 1) != 0) continue;
        int ok = user_check(name, password, &user) == 0;
        memset(password, 0, sizeof password);
        if (ok) {
            strcpy(p->home, user ? USER_HOMES "/" : FS_HOME);
            if (user) strcat(p->home, name);
            p->user = user;
            if (fs_chdir(p->home) != 0) fs_chdir("/");
            return;
        }
        process_sleep_ticks(TIMER_HZ);
        terminal_writestring("Wrong name or password.\n");
    }
}
