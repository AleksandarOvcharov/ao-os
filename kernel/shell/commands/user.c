/* Users and who may use a file: user, passwd, logout, whoami, stat, chmod, chown. */
#include "commands_internal.h"
#include "clipboard.h"
#include "ksignal.h"
#include "../core/shell_internal.h"
#include "user.h"

int only_root(void) {
    if (fs_user() == 0) return 0;
    terminal_writestring("Only root may do this. Use logout, and log in as root.\n");
    return 1;
}

/* 1: password has it. */
static int ask_new(const char* who, char password[128]) {
    char again[128];
    terminal_writestring("New password for ");
    terminal_writestring(who);
    int ok = ask_line(": ", password, 128, 1) == 0 && ask_line("Once more: ", again, sizeof again, 1) == 0;
    if (ok && !password[0]) { terminal_writestring("It cannot be empty.\n"); ok = 0; }
    else if (ok && strcmp(password, again) != 0) { terminal_writestring("They are not the same.\n"); ok = 0; }
    memset(again, 0, sizeof again);
    return ok;
}

static int new_password(const char* name, uint32_t* user) {
    char password[128];
    int ok = ask_new(name, password) && user_set(name, password, user) == 0;
    memset(password, 0, sizeof password);
    if (!ok) terminal_writestring("Nothing was changed.\n");
    return ok;
}

static void add(const char* name) {
    char home[32] = USER_HOMES "/";
    uint32_t user;
    int there = users_exist();
    if (strcmp(fs_get_type(), "ext4") != 0) {
        terminal_writestring("Users need AO OS on ext4: on FAT everyone can read every file.\n");
        return;
    }
    if (!user_name_ok(name) || strcmp(name, "root") == 0) {
        terminal_writestring("A name has up to 19 letters a-z, digits, - and _, and begins with a letter.\n");
        return;
    }
    if (!there) {
        fs_access_t closed = { 0, 0700 };
        terminal_writestring("From now on everyone logs in. root may do everything and needs a password, too.\n");
        if (!new_password("root", &user) || fs_set_access(FS_HOME, &closed) != 0) return;
    }
    if (!new_password(name, &user)) return;
    strcat(home, name);
    fs_mkdir(USER_HOMES);
    fs_mkdir(home);                             /* it may be there from before */
    fs_access_t own = { user, 0700 };
    if (fs_set_access(home, &own) != 0) { shell_error("Error: Could not make ", home); return; }
    terminal_writestring("User added: ");
    terminal_writestring(name);
    terminal_writestring("\n");
}

void cmd_user(const char* args) {
    if (!*args) {
        char name[USER_NAME];
        uint32_t user;
        int enabled;
        if (!users_exist()) terminal_writestring("No users: nobody logs in. user add <name> makes the first.\n");
        else for (int i = 0; user_at(i, name, &user, &enabled) == 0; i++) {
            terminal_writestring(name);
            terminal_writestring(enabled ? "\n" : " (cannot log in)\n");
        }
    } else if (only_root()) return;
    else if (strncmp(args, "add ", 4) == 0) add(args + 4);
    else if (strncmp(args, "del ", 4) == 0) {
        if (strcmp(args + 4, "root") == 0 || user_disable(args + 4) != 0) terminal_writestring("No such user\n");
        else terminal_writestring("This user cannot log in any more. The files stay; user add brings the user back.\n");
    } else terminal_writestring("Usage: user [add <name>|del <name>]\n");
}

void cmd_passwd(const char* args) {
    char me[USER_NAME], old[128];
    uint32_t user;
    user_name(fs_user(), me);
    const char* name = *args ? args : me;
    if (!users_exist()) { terminal_writestring("There are no users. user add <name> makes the first.\n"); return; }
    if (strcmp(name, me) != 0 && only_root()) return;
    if (user_number(name, &user) != 0) { terminal_writestring("No such user\n"); return; }
    if (fs_user() != 0) {
        int ok = ask_line("Old password: ", old, sizeof old, 1) == 0 && user_check(me, old, &user) == 0;
        memset(old, 0, sizeof old);
        if (!ok) { process_sleep_ticks(TIMER_HZ); terminal_writestring("Wrong password\n"); return; }
    }
    if (new_password(name, &user)) terminal_writestring("Password changed\n");
}

void cmd_logout(void) {
    process_t *me = process_get_current(), *list;
    if (!users_exist()) { terminal_writestring("There are no users. user add <name> makes the first.\n"); return; }
    if (me->pid || aode_active()) { terminal_writestring("Leave the desktop first: aode exit\n"); return; }
    if (me->user) {                             /* nothing of this user's stays, to look at what the next one types */
        uint64_t flags = process_table_lock();
        int n = process_list(&list);
        for (int i = 0; i < n; i++)
            if (list[i].is_user && list[i].program == &list[i] && process_there(&list[i]) && list[i].user == me->user) signal_post(&list[i], SIGKILL);
        process_table_unlock(flags);
    }
    clipboard_set("", 0);
    me->user = 0;
    strcpy(me->home, FS_HOME);
    shell_reset();
    login();
}

void cmd_whoami(void) {
    char name[USER_NAME];
    user_name(fs_user(), name);
    terminal_writestring(name);
    terminal_writestring("\n");
}

void cmd_stat(const char* args) {
    fs_access_t a;
    char name[USER_NAME], mode[] = "000 rwxrwxrwx\n";
    if (!*args) { terminal_writestring("Usage: stat <name>\n"); return; }
    if (fs_get_access(args, &a) != 0) { shell_error("Error: Not found, or not on ext4: ", args); return; }
    user_name(a.user, name);
    for (int i = 0; i < 3; i++) mode[i] = (char)('0' + (a.mode >> (6 - 3 * i) & 7));
    for (int i = 0; i < 9; i++) if (!(a.mode >> (8 - i) & 1)) mode[4 + i] = '-';
    terminal_writestring(name);
    terminal_writestring(" ");
    terminal_writestring(mode);
}

static void change(const char* path, const fs_access_t* a) {
    if (fs_set_access(path, a) == 0) cmd_stat(path);
    else shell_error("Error: Not yours, or not on ext4: ", path);
}

void cmd_chmod(const char* args) {
    fs_access_t a;
    int mode = 0, n = 0;
    for (; args[n] >= '0' && args[n] <= '7' && n < 3; n++) mode = mode * 8 + args[n] - '0';
    if (n != 3 || args[3] != ' ' || !args[4]) {
        terminal_writestring("Usage: chmod <mode> <name>\nmode: a digit for the owner, one for the owner's group and one for all others,\neach the sum of 4 (read), 2 (write) and 1 (enter a folder)\n");
        return;
    }
    if (fs_get_access(args + 4, &a) != 0) { shell_error("Error: Not found, or not on ext4: ", args + 4); return; }
    a.mode = mode;
    change(args + 4, &a);
}

void cmd_chown(const char* args) {
    char name[USER_NAME];
    fs_access_t a;
    int n = 0;
    while (args[n] && args[n] != ' ' && n < USER_NAME - 1) { name[n] = args[n]; n++; }
    name[n] = '\0';
    if (args[n] != ' ' || !args[n + 1]) { terminal_writestring("Usage: chown <user> <name>\n"); return; }
    if (only_root()) return;
    if (user_number(name, &a.user) != 0) { terminal_writestring("No such user\n"); return; }
    fs_access_t old;
    if (fs_get_access(args + n + 1, &old) != 0) { shell_error("Error: Not found, or not on ext4: ", args + n + 1); return; }
    a.mode = old.mode;
    change(args + n + 1, &a);
}
