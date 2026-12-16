/* Command history and browsing it with the arrow keys. */
#include "shell_internal.h"

#define HISTORY_SIZE 10

/* Read by the `history` command. */
char history[HISTORY_SIZE][MAX_COMMAND_LENGTH];
int history_count = 0;
static int history_index = 0;
static int browsing_history = 0;

void history_stop_browsing(void) {
    browsing_history = 0;
    history_index = 0;
}

void history_reset(void) {
    for (int i = 0; i < HISTORY_SIZE; i++) memset(history[i], 0, MAX_COMMAND_LENGTH);
    history_count = 0;
    history_stop_browsing();
}

void history_add(const char* cmd) {
    if (strlen(cmd) == 0) return;
    if (history_count > 0 && strcmp(history[0], cmd) == 0) return;
    for (int i = HISTORY_SIZE - 1; i > 0; i--) strcpy(history[i], history[i - 1]);
    strcpy(history[0], cmd);
    if (history_count < HISTORY_SIZE) history_count++;
}

static void clear_current_line(void) {
    for (int i = 0; i < command_index; i++) terminal_backspace();
}

static void load(int index) {
    if (index < 0 || index >= history_count) return;
    clear_current_line();
    strcpy(command_buffer, history[index]);
    command_index = strlen(command_buffer);
    terminal_writestring(command_buffer);
}

void history_up(void) {
    if (history_count == 0) return;
    if (!browsing_history) {
        browsing_history = 1;
        history_index = 0;
    } else if (history_index < history_count - 1) {
        history_index++;
    }
    load(history_index);
}

void history_down(void) {
    if (!browsing_history) return;
    if (history_index > 0) {
        load(--history_index);
    } else {
        browsing_history = 0;
        clear_current_line();
        shell_clear_command();
    }
}
