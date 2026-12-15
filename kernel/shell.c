#include "shell.h"
#include "vga.h"
#include "keyboard.h"
#include "string.h"
#include "commands.h"
#include "fs.h"
#include "aob.h"
#include "elf.h"
#include "process.h"
#include "pipe.h"

#define MAX_COMMAND_LENGTH 256
#define HISTORY_SIZE 10

static char command_buffer[MAX_COMMAND_LENGTH];
static int command_index = 0;

char history[HISTORY_SIZE][MAX_COMMAND_LENGTH];
int history_count = 0;
static int history_index = 0;
static int browsing_history = 0;
static uint8_t user_color = 0;

void shell_print_prompt(void) {
    uint8_t prompt_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    terminal_setcolor(prompt_color);
    terminal_writestring("AO-OS:");
    
    uint8_t path_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    terminal_setcolor(path_color);
    terminal_writestring(fs_getcwd());
    
    terminal_setcolor(prompt_color);
    terminal_writestring("> ");
    terminal_setcolor(user_color);
}

void shell_clear_command(void) {
    memset(command_buffer, 0, MAX_COMMAND_LENGTH);
    command_index = 0;
}

void shell_set_color(uint8_t color) {
    user_color = color;
    terminal_setcolor(color);
}

static void shell_add_to_history(const char* cmd) {
    if (strlen(cmd) == 0) {
        return;
    }
    
    if (history_count > 0 && strcmp(history[0], cmd) == 0) {
        return;
    }
    
    for (int i = HISTORY_SIZE - 1; i > 0; i--) {
        strcpy(history[i], history[i - 1]);
    }
    
    strcpy(history[0], cmd);
    
    if (history_count < HISTORY_SIZE) {
        history_count++;
    }
}

static void shell_clear_current_line(void) {
    for (int i = 0; i < command_index; i++) {
        terminal_backspace();
    }
}

static void shell_load_from_history(int index) {
    if (index < 0 || index >= history_count) {
        return;
    }
    
    shell_clear_current_line();
    
    strcpy(command_buffer, history[index]);
    command_index = strlen(command_buffer);
    
    terminal_writestring(command_buffer);
}

// Write argc/argv to fixed address 0x00091000 for user programs
// Layout: [uint64_t argc][uint64_t argv[0]..argv[N-1]][strings...]
#define ARGV_BASE 0x00091000
#define ARGV_MAX  16

static void shell_setup_args(const char* full_cmd) {
    volatile uint64_t* base = (volatile uint64_t*)ARGV_BASE;
    // String storage starts after argc + ARGV_MAX pointers (each 8 bytes)
    char* strbuf = (char*)(ARGV_BASE + 8 + ARGV_MAX * 8);
    int strbuf_pos = 0;
    int argc = 0;

    const char* p = full_cmd;
    while (*p && argc < ARGV_MAX) {
        // Skip spaces
        while (*p == ' ') p++;
        if (!*p) break;
        // Find end of token
        const char* tok_start = p;
        while (*p && *p != ' ') p++;
        int tok_len = (int)(p - tok_start);
        // Write pointer into argv slot
        base[1 + argc] = (uint64_t)(uintptr_t)(ARGV_BASE + 8 + ARGV_MAX * 8 + strbuf_pos);
        // Copy string
        for (int i = 0; i < tok_len; i++) strbuf[strbuf_pos++] = tok_start[i];
        strbuf[strbuf_pos++] = '\0';
        argc++;
    }
    base[0] = (uint64_t)argc;
}

static void shell_pipeline_error(const char* msg) {
    uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    terminal_setcolor(error_color);
    terminal_writestring(msg);
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}

/* True if the first whitespace-delimited token of `s` ends in ".aob" or
 * ".elf"; sets *is_elf accordingly. Shell builtins (ls, cat, ...) and
 * `.bin` can't be on either side of a pipe - they aren't separate
 * processes (see kernel/shell/commands.c), so there's nothing real for a
 * kernel pipe to connect. */
static int shell_is_pipeable(const char* s, size_t name_len, int* is_elf) {
    if (name_len > 4 && strncmp(s + name_len - 4, ".aob", 4) == 0) { *is_elf = 0; return 1; }
    if (name_len > 4 && strncmp(s + name_len - 4, ".elf", 4) == 0) { *is_elf = 1; return 1; }
    return 0;
}

/* Runs `left | right`: creates a pipe, spawns both sides detached (so
 * neither call blocks here before the other is even running) with stdio
 * wired to the pipe, then waits for both - left first, since pipe.c's
 * pipe_close_*_end() is called immediately on process exit/terminate (not
 * only once reaped), so waiting on left first can never deadlock against
 * right exiting first either. */
static void shell_run_pipeline(char* left, char* right) {
    while (*left == ' ') left++;
    size_t llen = strlen(left);
    while (llen > 0 && left[llen - 1] == ' ') left[--llen] = '\0';

    while (*right == ' ') right++;
    size_t rlen = strlen(right);
    while (rlen > 0 && right[rlen - 1] == ' ') right[--rlen] = '\0';

    if (llen == 0 || rlen == 0) {
        shell_pipeline_error("Usage: cmd1.aob|.elf | cmd2.aob|.elf\n");
        return;
    }

    if (right[rlen - 1] == '&') {
        shell_pipeline_error("Error: backgrounding a pipeline isn't supported (no 'cmd1 | cmd2 &')\n");
        return;
    }

    size_t lname_len = 0;
    while (lname_len < llen && left[lname_len] != ' ') lname_len++;
    size_t rname_len = 0;
    while (rname_len < rlen && right[rname_len] != ' ') rname_len++;

    int left_is_elf = 0, right_is_elf = 0;
    if (!shell_is_pipeable(left, lname_len, &left_is_elf) ||
        !shell_is_pipeable(right, rname_len, &right_is_elf)) {
        shell_pipeline_error("Error: pipes only connect .aob/.elf executables, not shell builtins\n");
        return;
    }
    if (lname_len >= 256 || rname_len >= 256) {
        shell_pipeline_error("Error: filename too long\n");
        return;
    }

    char left_name[256], right_name[256];
    memcpy(left_name, left, lname_len);
    left_name[lname_len] = '\0';
    memcpy(right_name, right, rname_len);
    right_name[rname_len] = '\0';

    int pidx = pipe_create();
    if (pidx < 0) {
        shell_pipeline_error("Error: no free pipes\n");
        return;
    }

    int pid1;
    aob_context_t lctx;
    if (left_is_elf) {
        pid1 = elf_spawn(left_name, left, 1, -1, pidx);
    } else if (aob_load(left_name, &lctx) == 0) {
        pid1 = aob_spawn(&lctx, left, 1, -1, pidx);
        aob_unload(&lctx);
    } else {
        pid1 = -1;
    }
    if (pid1 <= 0) {
        shell_pipeline_error("Error: failed to start left side of pipeline\n");
        pipe_close_write_end(pidx);
        pipe_close_read_end(pidx);
        return;
    }

    int pid2;
    aob_context_t rctx;
    if (right_is_elf) {
        pid2 = elf_spawn(right_name, right, 1, pidx, -1);
    } else if (aob_load(right_name, &rctx) == 0) {
        pid2 = aob_spawn(&rctx, right, 1, pidx, -1);
        aob_unload(&rctx);
    } else {
        pid2 = -1;
    }
    if (pid2 <= 0) {
        shell_pipeline_error("Error: failed to start right side of pipeline\n");
        /* process_terminate() closes pid1's own stdout_pipe end for us;
         * nobody ever took ownership of the read end, so close it here. */
        process_terminate((uint64_t)pid1);
        process_wait((uint64_t)pid1);
        pipe_close_read_end(pidx);
        return;
    }

    process_wait((uint64_t)pid1);
    process_wait((uint64_t)pid2);
}

void shell_execute_command(const char* cmd) {
    if (strlen(cmd) == 0) {
        return;
    }

    process_reap_terminated();

    char exec_cmd[MAX_COMMAND_LENGTH];
    strncpy(exec_cmd, cmd, MAX_COMMAND_LENGTH - 1);
    exec_cmd[MAX_COMMAND_LENGTH - 1] = '\0';

    /* Pipelines are handled entirely separately from - and before - the
     * normal single-command dispatch below (background included; `&`
     * after a pipe isn't supported and falls through to "only a single
     * pipe is supported" or gets silently absorbed into the second
     * command's name, so reject it explicitly instead). */
    {
        int pipe_pos = -1, pipe_count = 0;
        for (int i = 0; exec_cmd[i]; i++) {
            if (exec_cmd[i] == '|') {
                if (pipe_pos < 0) pipe_pos = i;
                pipe_count++;
            }
        }
        if (pipe_count > 1) {
            shell_pipeline_error("Error: only a single pipe is supported (cmd1 | cmd2)\n");
            return;
        }
        if (pipe_pos >= 0) {
            exec_cmd[pipe_pos] = '\0';
            shell_run_pipeline(exec_cmd, exec_cmd + pipe_pos + 1);
            return;
        }
    }

    int background = 0;
    size_t exec_len = strlen(exec_cmd);
    while (exec_len > 0 && exec_cmd[exec_len - 1] == ' ') exec_cmd[--exec_len] = '\0';
    if (exec_len > 0 && exec_cmd[exec_len - 1] == '&') {
        background = 1;
        exec_cmd[--exec_len] = '\0';
        while (exec_len > 0 && exec_cmd[exec_len - 1] == ' ') exec_cmd[--exec_len] = '\0';
    }

    char* space = exec_cmd;
    while (*space && *space != ' ') space++;

    size_t cmd_len = space - exec_cmd;
    const char* args = (*space) ? space + 1 : "";

    if (strncmp(cmd, "help", cmd_len) == 0 && cmd_len == 4) {
        cmd_help();
    } else if (strncmp(cmd, "clear", cmd_len) == 0 && cmd_len == 5) {
        cmd_clear();
    } else if (strncmp(cmd, "echo", cmd_len) == 0 && cmd_len == 4) {
        cmd_echo(args);
    } else if (strncmp(cmd, "about", cmd_len) == 0 && cmd_len == 5) {
        cmd_about();
    } else if (strncmp(cmd, "kernel", cmd_len) == 0 && cmd_len == 6) {
        cmd_kernel(args);
    } else if (strncmp(cmd, "sysinfo", cmd_len) == 0 && cmd_len == 7) {
        cmd_sysinfo();
    } else if (strncmp(cmd, "diskinfo", cmd_len) == 0 && cmd_len == 8) {
        cmd_diskinfo();
    } else if (strncmp(cmd, "netstat", cmd_len) == 0 && cmd_len == 7) {
        cmd_netstat();
    } else if (strncmp(cmd, "ping", cmd_len) == 0 && cmd_len == 4) {
        cmd_ping(args);
    } else if (strncmp(cmd, "ifconfig", cmd_len) == 0 && cmd_len == 8) {
        cmd_ifconfig();
    } else if (strncmp(cmd, "dhcp", cmd_len) == 0 && cmd_len == 4) {
        cmd_dhcp();
    } else if (strncmp(cmd, "nslookup", cmd_len) == 0 && cmd_len == 8) {
        cmd_nslookup(args);
    } else if (strncmp(cmd, "wget", cmd_len) == 0 && cmd_len == 4) {
        cmd_wget(args);
    } else if (strncmp(cmd, "udp-send", cmd_len) == 0 && cmd_len == 8) {
        cmd_udp_send(args);
    } else if (strncmp(cmd, "udp-listen", cmd_len) == 0 && cmd_len == 10) {
        cmd_udp_listen();
    } else if (strncmp(cmd, "tcp-connect", cmd_len) == 0 && cmd_len == 11) {
        cmd_tcp_connect(args);
    } else if (strncmp(cmd, "tcp-send", cmd_len) == 0 && cmd_len == 8) {
        cmd_tcp_send(args);
    } else if (strncmp(cmd, "tcp-recv", cmd_len) == 0 && cmd_len == 8) {
        cmd_tcp_recv();
    } else if (strncmp(cmd, "tcp-close", cmd_len) == 0 && cmd_len == 9) {
        cmd_tcp_close();
    } else if (strncmp(cmd, "tcp-status", cmd_len) == 0 && cmd_len == 10) {
        cmd_tcp_status();
    } else if (strncmp(cmd, "sconsole", cmd_len) == 0 && cmd_len == 8) {
        cmd_sconsole(args);
    } else if (strcmp(exec_cmd, "checkfs") == 0) {
        cmd_checkfs();
    } else if (strncmp(exec_cmd, "mount", cmd_len) == 0 && cmd_len == 5) {
        cmd_mount(args);
    } else if (strncmp(exec_cmd, "umount", cmd_len) == 0 && cmd_len == 6) {
        cmd_umount(args);
    } else if (strcmp(exec_cmd, "mounts") == 0) {
        cmd_mounts();
    } else if (strcmp(exec_cmd, "install") == 0) {
        cmd_install();
    } else if (strncmp(cmd, "mkdir", cmd_len) == 0 && cmd_len == 5) {
        cmd_mkdir(args);
    } else if (strncmp(cmd, "rmdir", cmd_len) == 0 && cmd_len == 5) {
        cmd_rmdir(args);
    } else if (strncmp(cmd, "cd", cmd_len) == 0 && cmd_len == 2) {
        cmd_cd(args);
    } else if (strncmp(cmd, "pwd", cmd_len) == 0 && cmd_len == 3) {
        cmd_pwd();
    } else if (strncmp(cmd, "ls", cmd_len) == 0 && cmd_len == 2) {
        cmd_ls();
    } else if (strncmp(cmd, "cat", cmd_len) == 0 && cmd_len == 3) {
        cmd_cat(args);
    } else if (strncmp(cmd, "edit", cmd_len) == 0 && cmd_len == 4) {
        cmd_edit(args);
    } else if (strncmp(cmd, "write", cmd_len) == 0 && cmd_len == 5) {
        cmd_write(args);
    } else if (strncmp(cmd, "rm", cmd_len) == 0 && cmd_len == 2) {
        cmd_rm(args);
    } else if (strncmp(cmd, "touch", cmd_len) == 0 && cmd_len == 5) {
        cmd_touch(args);
    } else if (strncmp(cmd, "mem", cmd_len) == 0 && cmd_len == 3) {
        cmd_mem();
    } else if (strncmp(cmd, "uptime", cmd_len) == 0 && cmd_len == 6) {
        cmd_uptime();
    } else if (strncmp(cmd, "color", cmd_len) == 0 && cmd_len == 5) {
        cmd_color(args);
    } else if (strncmp(cmd, "reboot", cmd_len) == 0 && cmd_len == 6) {
        cmd_reboot();
    } else if (strncmp(cmd, "shutdown", cmd_len) == 0 && cmd_len == 8) {
        cmd_shutdown();
    } else if (strncmp(cmd, "divan", cmd_len) == 0 && cmd_len == 5) {
        cmd_divan();
    } else if (strncmp(cmd, "cp", cmd_len) == 0 && cmd_len == 2) {
        cmd_cp(args);
    } else if (strncmp(cmd, "mv", cmd_len) == 0 && cmd_len == 2) {
        cmd_mv(args);
    } else if (strncmp(cmd, "rename", cmd_len) == 0 && cmd_len == 6) {
        cmd_rename(args);
    } else if (strncmp(cmd, "which", cmd_len) == 0 && cmd_len == 5) {
        cmd_which(args);
    } else if (strncmp(cmd, "tree", cmd_len) == 0 && cmd_len == 4) {
        cmd_tree();
    } else if (strncmp(cmd, "date", cmd_len) == 0 && cmd_len == 4) {
        cmd_date();
    } else if (strncmp(cmd, "hexdump", cmd_len) == 0 && cmd_len == 7) {
        cmd_hexdump(args);
    } else if (strncmp(cmd, "wc", cmd_len) == 0 && cmd_len == 2) {
        cmd_wc(args);
    } else if (strncmp(cmd, "head", cmd_len) == 0 && cmd_len == 4) {
        cmd_head(args);
    } else if (strncmp(cmd, "sleep", cmd_len) == 0 && cmd_len == 5) {
        cmd_sleep(args);
    } else if (strncmp(cmd, "history", cmd_len) == 0 && cmd_len == 7) {
        cmd_history();
    } else if (strncmp(cmd, "neofetch", cmd_len) == 0 && cmd_len == 8) {
        cmd_neofetch();
    } else if (strncmp(cmd, "calc", cmd_len) == 0 && cmd_len == 4) {
        cmd_calc(args);
    } else if (strncmp(cmd, "waitpid", cmd_len) == 0 && cmd_len == 7) {
        cmd_waitpid(args);
    } else if (strncmp(exec_cmd, "ps", cmd_len) == 0 && cmd_len == 2) {
        /* List processes */
        process_t* list;
        int max = process_list(&list);
        uint8_t hdr_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
        uint8_t normal = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(hdr_color);
        terminal_writestring("PID  STATE       NAME\n");
        terminal_setcolor(normal);
        for (int i = 0; i < max; i++) {
            if (list[i].state == PROC_UNUSED) continue;
            /* PID */
            char num[8];
            int n = (int)list[i].pid;
            int pos = 0;
            if (n == 0) { num[pos++] = '0'; }
            else { char tmp[8]; int tp = 0; while (n > 0) { tmp[tp++] = '0' + (n % 10); n /= 10; }
                   for (int j = tp - 1; j >= 0; j--) num[pos++] = tmp[j]; }
            num[pos] = '\0';
            terminal_writestring(num);
            /* Pad */
            for (int j = pos; j < 5; j++) terminal_writestring(" ");
            /* State */
            const char* state = process_state_name(list[i].state);
            terminal_writestring(state);
            int slen = (int)strlen(state);
            for (int j = slen; j < 12; j++) terminal_writestring(" ");
            /* Name */
            terminal_writestring(list[i].name);
            if (list[i].is_user) terminal_writestring(" [user]");
            terminal_writestring("\n");
        }
    } else if (strncmp(exec_cmd, "reap", cmd_len) == 0 && cmd_len == 4) {
        int n = process_reap_terminated();
        terminal_writestring("Reaped ");
        char b[16]; int i = 0; if (n == 0) b[i++] = '0'; else { char t[16]; int j=0; while(n>0){t[j++]=(char)('0'+(n%10)); n/=10;} while(j>0)b[i++]=t[--j]; }
        b[i] = '\0';
        terminal_writestring(b);
        terminal_writestring(" background processes\n");
    } else if (strncmp(exec_cmd, "kill", cmd_len) == 0 && cmd_len == 4) {
        if (strlen(args) == 0) {
            terminal_writestring("Usage: kill <pid>\n");
        } else {
            int pid = 0;
            const char* p = args;
            while (*p >= '0' && *p <= '9') { pid = pid * 10 + (*p - '0'); p++; }
            if (pid == 0) {
                terminal_writestring("Cannot kill kernel process\n");
            } else {
                process_terminate((uint64_t)pid);
                terminal_writestring("Process terminated\n");
            }
        }
    } else {
        // Check if command ends with .aob (AOB executable)
        if (cmd_len > 4 && strncmp(exec_cmd + cmd_len - 4, ".aob", 4) == 0) {
            // Execute AOB binary
            aob_context_t ctx;
            char filename[256];
            memcpy(filename, exec_cmd, cmd_len);
            filename[cmd_len] = '\0';

            if (aob_load(filename, &ctx) == 0) {
                int r = aob_spawn(&ctx, exec_cmd, background, -1, -1);
                if (background && r > 0) {
                    terminal_writestring("[bg] started pid ");
                    char b[16]; int n=r,i=0; char t[16]; int j=0; while(n>0){t[j++]=(char)('0'+(n%10)); n/=10;} while(j>0)b[i++]=t[--j]; b[i]='\0';
                    terminal_writestring(b);
                    terminal_writestring("\n");
                } else if (r != 0) {
                    /* aob_spawn can fail after a successful load - most
                     * commonly process_create() finding no free process
                     * slot (MAX_PROCESSES reached). Without this, that
                     * failure was previously silent: the shell just
                     * returned to a fresh prompt with no explanation. */
                    uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                    terminal_setcolor(error_color);
                    terminal_writestring("Error: Failed to execute ");
                    terminal_writestring(filename);
                    terminal_writestring("\n");
                    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
                }
                aob_unload(&ctx);
            } else {
                uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                terminal_setcolor(error_color);
                terminal_writestring("Error: Failed to load or execute ");
                terminal_writestring(filename);
                terminal_writestring("\n");
                terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            }
        } else if (cmd_len > 4 && strncmp(exec_cmd + cmd_len - 4, ".elf", 4) == 0) {
            char filename[256];
            memcpy(filename, exec_cmd, cmd_len);
            filename[cmd_len] = '\0';

            int r = elf_spawn(filename, exec_cmd, background, -1, -1);
            if (background && r > 0) {
                terminal_writestring("[bg] started pid ");
                char b[16]; int n=r,i=0; char t[16]; int j=0; while(n>0){t[j++]=(char)('0'+(n%10)); n/=10;} while(j>0)b[i++]=t[--j]; b[i]='\0';
                terminal_writestring(b);
                terminal_writestring("\n");
            } else if (r != 0) {
                uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                terminal_setcolor(error_color);
                terminal_writestring("Error: Failed to load or execute ");
                terminal_writestring(filename);
                terminal_writestring("\n");
                terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            }
        } else if (cmd_len > 4 && strncmp(exec_cmd + cmd_len - 4, ".bin", 4) == 0) {
            // Execute raw binary
            char filename[256];
            memcpy(filename, exec_cmd, cmd_len);
            filename[cmd_len] = '\0';
            
            static char bin_buffer[16384];
            uint32_t file_size;
            
            if (fs_read(filename, bin_buffer, &file_size, sizeof(bin_buffer)) == 0) {
                if (file_size > 0 && file_size <= 16384) {
                    // Copy binary to fixed address 0x200000 so string literals
                    // resolve correctly (compiled with -Ttext=0x200000)
                    char* exec_addr = (char*)0x00200000;
                    memcpy(exec_addr, bin_buffer, file_size);
                    // Write argc/argv to 0x00091000
                    shell_setup_args(exec_cmd);
                    void (*entry_func)(void) = (void (*)(void))exec_addr;
                    entry_func();
                } else {
                    uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                    terminal_setcolor(error_color);
                    terminal_writestring("Error: Binary size invalid (0 or >16KB)\n");
                    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
                }
            } else {
                uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
                terminal_setcolor(error_color);
                terminal_writestring("Error: Failed to load ");
                terminal_writestring(filename);
                terminal_writestring("\n");
                terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            }
        } else {
            uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
            terminal_setcolor(error_color);
            terminal_writestring("Unknown command: ");
            terminal_writestring(exec_cmd);
            terminal_writestring("\n");
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            terminal_writestring("Type 'help' for available commands.\n");
        }
    }
}

void shell_init(void) {
    terminal_clear();
    
    for (int i = 0; i < HISTORY_SIZE; i++) {
        memset(history[i], 0, MAX_COMMAND_LENGTH);
    }
    history_count = 0;
    history_index = 0;
    browsing_history = 0;
    
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t normal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    user_color = normal_color;
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  Welcome to AO OS!\n");
    terminal_writestring("  Aleksandar Ovcharov's Operating System\n");
    terminal_writestring("========================================\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("\n");
    terminal_writestring("Type 'help' for available commands.\n");
    terminal_writestring("\n");
    
    shell_clear_command();
}

void shell_run(void) {
    shell_print_prompt();
    
    while (1) {
        unsigned char c = keyboard_getchar();

        if (c == 0) {
            asm volatile("hlt");
            continue;
        }
        
        if (c == KEY_PAGEUP) {
            terminal_scroll_up();
            continue;
        }
        
        if (c == KEY_PAGEDOWN) {
            terminal_scroll_down();
            continue;
        }
        
        if (c == KEY_UP) {
            if (history_count > 0) {
                if (!browsing_history) {
                    browsing_history = 1;
                    history_index = 0;
                } else if (history_index < history_count - 1) {
                    history_index++;
                }
                shell_load_from_history(history_index);
            }
        } else if (c == KEY_DOWN) {
            if (browsing_history) {
                if (history_index > 0) {
                    history_index--;
                    shell_load_from_history(history_index);
                } else {
                    browsing_history = 0;
                    shell_clear_current_line();
                    shell_clear_command();
                }
            }
        } else if (c == '\n') {
            terminal_putchar('\n');
            command_buffer[command_index] = '\0';
            shell_add_to_history(command_buffer);
            shell_execute_command(command_buffer);
            shell_clear_command();
            browsing_history = 0;
            history_index = 0;
            shell_print_prompt();
        } else if (c == '\b') {
            if (command_index > 0) {
                command_index--;
                command_buffer[command_index] = '\0';
                terminal_backspace();
            }
        } else if (c < 0x80 && command_index < MAX_COMMAND_LENGTH - 1) {
            command_buffer[command_index++] = c;
            terminal_putchar(c);
        }
    }
}
