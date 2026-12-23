/* Splitting a command line and finding what runs it: a pipeline, a built-in
 * from the table below, or a program file. */
#include "shell_internal.h"
#include "commands.h"
#include "process.h"

typedef struct {
    const char* name;
    void (*with_args)(const char* args);
    void (*no_args)(void);
    int bare;          /* matches only when nothing follows the name */
} command_t;

static const command_t commands[] = {
    { "help",        0, cmd_help, 0 },
    { "clear",       0, cmd_clear, 0 },
    { "aode",        cmd_aode, 0, 0 },
    { "echo",        cmd_echo, 0, 0 },
    { "about",       0, cmd_about, 0 },
    { "kernel",      cmd_kernel, 0, 0 },
    { "sysinfo",     0, cmd_sysinfo, 0 },
    { "diskinfo",    0, cmd_diskinfo, 0 },
    { "netstat",     0, cmd_netstat, 0 },
    { "ping",        cmd_ping, 0, 0 },
    { "netconf",     0, cmd_netconf, 0 },
    { "dhcp",        0, cmd_dhcp, 0 },
    { "nslookup",    cmd_nslookup, 0, 0 },
    { "wget",        cmd_wget, 0, 0 },
    { "udp-send",    cmd_udp_send, 0, 0 },
    { "udp-listen",  0, cmd_udp_listen, 0 },
    { "tcp-connect", cmd_tcp_connect, 0, 0 },
    { "tcp-send",    cmd_tcp_send, 0, 0 },
    { "tcp-recv",    0, cmd_tcp_recv, 0 },
    { "tcp-close",   0, cmd_tcp_close, 0 },
    { "tcp-status",  0, cmd_tcp_status, 0 },
    { "sconsole",    cmd_sconsole, 0, 0 },
    { "checkfs",     0, cmd_checkfs, 1 },
    { "mount",       cmd_mount, 0, 0 },
    { "umount",      cmd_umount, 0, 0 },
    { "mounts",      0, cmd_mounts, 1 },
    { "install",     0, cmd_install, 1 },
    { "mkdir",       cmd_mkdir, 0, 0 },
    { "rmdir",       cmd_rmdir, 0, 0 },
    { "cd",          cmd_cd, 0, 0 },
    { "pwd",         0, cmd_pwd, 0 },
    { "ls",          0, cmd_ls, 0 },
    { "cat",         cmd_cat, 0, 0 },
    { "edit",        cmd_edit, 0, 0 },
    { "write",       cmd_write, 0, 0 },
    { "rm",          cmd_rm, 0, 0 },
    { "touch",       cmd_touch, 0, 0 },
    { "mem",         0, cmd_mem, 0 },
    { "uptime",      0, cmd_uptime, 0 },
    { "color",       cmd_color, 0, 0 },
    { "reboot",      0, cmd_reboot, 0 },
    { "shutdown",    0, cmd_shutdown, 0 },
    { "divan",       0, cmd_divan, 0 },
    { "cp",          cmd_cp, 0, 0 },
    { "mv",          cmd_mv, 0, 0 },
    { "rename",      cmd_rename, 0, 0 },
    { "which",       cmd_which, 0, 0 },
    { "tree",        0, cmd_tree, 0 },
    { "date",        0, cmd_date, 0 },
    { "hexdump",     cmd_hexdump, 0, 0 },
    { "wc",          cmd_wc, 0, 0 },
    { "head",        cmd_head, 0, 0 },
    { "sleep",       cmd_sleep, 0, 0 },
    { "history",     0, cmd_history, 0 },
    { "keyb",        cmd_keyb, 0, 0 },
    { "neofetch",    0, cmd_neofetch, 0 },
    { "calc",        cmd_calc, 0, 0 },
    { "waitpid",     cmd_waitpid, 0, 0 },
    { "ps",          0, cmd_ps, 0 },
    { "reap",        0, cmd_reap, 0 },
    { "kill",        cmd_kill, 0, 0 },
};

const char* shell_builtin(int i) {
    return i < (int)(sizeof(commands) / sizeof(commands[0])) ? commands[i].name : 0;
}

int shell_is_builtin(const char* name) {
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); i++)
        if (strcmp(commands[i].name, name) == 0) return 1;
    return 0;
}

static int run_builtin(const char* line, size_t name_len, const char* args) {
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); i++) {
        const command_t* c = &commands[i];
        if (strlen(c->name) != name_len || strncmp(line, c->name, name_len) != 0) continue;
        if (c->bare && line[name_len]) continue;
        if (c->with_args) c->with_args(args);
        else c->no_args();
        return 1;
    }
    return 0;
}

static void trim_end(char* s) {
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = '\0';
}

void shell_execute_command(const char* cmd) {
    if (strlen(cmd) == 0) return;

    process_reap_terminated();

    char line[MAX_COMMAND_LENGTH];
    strncpy(line, cmd, MAX_COMMAND_LENGTH - 1);
    line[MAX_COMMAND_LENGTH - 1] = '\0';

    /* Pipelines come first: `&` after a pipe is rejected over there. */
    int pipe_pos = -1, pipes = 0;
    for (int i = 0; line[i]; i++) {
        if (line[i] != '|') continue;
        if (pipe_pos < 0) pipe_pos = i;
        pipes++;
    }
    if (pipes > 1) {
        shell_error("Error: only a single pipe is supported (cmd1 | cmd2)", 0);
        return;
    }
    if (pipes == 1) {
        line[pipe_pos] = '\0';
        shell_run_pipeline(line, line + pipe_pos + 1);
        return;
    }

    int background = 0;
    trim_end(line);
    size_t len = strlen(line);
    if (len > 0 && line[len - 1] == '&') {
        background = 1;
        line[len - 1] = '\0';
        trim_end(line);
    }

    size_t name_len = 0;
    while (line[name_len] && line[name_len] != ' ') name_len++;
    const char* args = line[name_len] ? line + name_len + 1 : "";

    if (run_builtin(line, name_len, args)) return;
    if (shell_run_program(line, name_len, background)) return;

    shell_error("Unknown command: ", line);
    terminal_writestring("Type 'help' for available commands.\n");
}
