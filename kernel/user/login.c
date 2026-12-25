/* Asking for a name and a password. */
#include "user.h"
#include "cp1251.h"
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
        unsigned char c = keyboard_getchar();
        if (!c) {
            if (terminal_current()->shell.closing) return -1;
            signal_interrupted();
            process_idle();
        } else if (c == '\n') break;
        else if (c == '\b') {
            if (n && n-- && !hidden) terminal_putchar('\b');
        } else if (cp1251_is_text(c) && n < max - 1) {
            out[n++] = (char)c;
            if (!hidden) terminal_putchar((char)c);
        }
    }
    out[n] = '\0';
    terminal_writestring("\n");
    return 0;
}

void login(void) {
    char name[USER_NAME], password[64];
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
