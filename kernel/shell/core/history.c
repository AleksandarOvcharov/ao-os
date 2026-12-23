/* Command history and browsing it with the arrow keys. */
#include "shell_internal.h"

void history_stop_browsing(void) {
    shell_t* sh = shell_self();
    sh->browsing = 0;
    sh->history_index = 0;
}

void history_reset(void) {
    shell_t* sh = shell_self();
    for (int i = 0; i < HISTORY_SIZE; i++) memset(sh->history[i], 0, MAX_COMMAND_LENGTH);
    sh->history_count = 0;
    history_stop_browsing();
}

void history_add(const char* cmd) {
    shell_t* sh = shell_self();
    if (strlen(cmd) == 0) return;
    if (sh->history_count > 0 && strcmp(sh->history[0], cmd) == 0) return;
    for (int i = HISTORY_SIZE - 1; i > 0; i--) strcpy(sh->history[i], sh->history[i - 1]);
    strcpy(sh->history[0], cmd);
    if (sh->history_count < HISTORY_SIZE) sh->history_count++;
}

static void load(int index) {
    shell_t* sh = shell_self();
    if (index < 0 || index >= sh->history_count) return;
    line_set(sh->history[index]);
}

void history_up(void) {
    shell_t* sh = shell_self();
    if (sh->history_count == 0) return;
    if (!sh->browsing) {
        sh->browsing = 1;
        sh->history_index = 0;
    } else if (sh->history_index < sh->history_count - 1) {
        sh->history_index++;
    }
    load(sh->history_index);
}

void history_down(void) {
    shell_t* sh = shell_self();
    if (!sh->browsing) return;
    if (sh->history_index > 0) {
        load(--sh->history_index);
    } else {
        sh->browsing = 0;
        line_set("");
    }
}
