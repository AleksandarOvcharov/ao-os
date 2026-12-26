/* Process commands. */
#include "commands_internal.h"
#include "ksignal.h"

void cmd_waitpid(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: waitpid <pid>\n");
        return;
    }
    uint64_t pid = 0;
    while (*args >= '0' && *args <= '9') {
        pid = pid * 10 + (uint64_t)(*args - '0');
        args++;
    }
    int status = 0;
    int r = process_waitpid(pid, &status, 0);
    if (r < 0) {
        terminal_writestring("waitpid failed\n");
        return;
    }
    terminal_writestring("pid exited with status ");
    print_uint32((uint32_t)status);
    terminal_writestring("\n");
}

static void print_padded(const char* text, int width) {
    terminal_writestring(text);
    for (int i = (int)strlen(text); i < width; i++) terminal_writestring(" ");
}

void cmd_ps(void) {
    process_t* list;
    int max = process_list(&list);
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    terminal_writestring("PID  PPID STATE       NAME\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    for (int i = 0; i < max; i++) {
        if (!process_there(&list[i])) continue;
        char num[12], tmp[12];
        int n = (int)list[i].pid, len = 0, pos = 0;
        do { tmp[len++] = (char)('0' + n % 10); n /= 10; } while (n > 0);
        while (len > 0) num[pos++] = tmp[--len];
        num[pos] = '\0';
        print_padded(num, 5);
        n = (int)list[i].parent_pid;
        len = pos = 0;
        do { tmp[len++] = (char)('0' + n % 10); n /= 10; } while (n > 0);
        while (len > 0) num[pos++] = tmp[--len];
        num[pos] = '\0';
        print_padded(num, 5);
        print_padded(process_state_name(list[i].state), 12);
        terminal_writestring(list[i].name);
        if (list[i].program != &list[i]) terminal_writestring(" [thread]");
        else if (list[i].is_user) terminal_writestring(" [user]");
        terminal_writestring("\n");
    }
}

void cmd_reap(void) {
    int n = process_reap_terminated();
    terminal_writestring("Reaped ");
    print_uint32((uint32_t)n);
    terminal_writestring(" background processes\n");
}

void cmd_kill(const char* args) {
    if (strlen(args) == 0) {
        terminal_writestring("Usage: kill <pid>\n");
        return;
    }
    int pid = 0;
    for (const char* p = args; *p >= '0' && *p <= '9'; p++) pid = pid * 10 + (*p - '0');
    if (pid == 0) {
        terminal_writestring("Cannot kill kernel process\n");
        return;
    }
    uint64_t flags = process_table_lock();
    process_t* target = process_get((uint64_t)pid);
    int there = target && target->state != PROC_TERMINATED, may = there && process_may_end(target);
    /* The process dies when it next returns to user mode or leaves a wait, not
     * in the middle of a file or network operation. */
    if (may) signal_post(target, SIGKILL);
    process_table_unlock(flags);
    terminal_writestring(may ? "Process killed\n" : there ? "It belongs to another user\n" : "No such process\n");
}
