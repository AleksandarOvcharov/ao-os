/* As many programs and threads at the same time as the system has room for, each with a file open. Run by
 * tools/tests/qemu_process.py. */
#include "ao.h"

static int pids[300], failures;
static ao_process_t list[300];

static void check(const char* what, int ok) {
    if (!ok) failures++;
    ao_print(what);
    ao_println(ok ? " ok" : " FAIL");
}

/* Input: ends when the parent lets go. Errors: a letter there says that this one is ready. */
static int wait_for_end(void* arg) {
    char c = 0;
    ao_fwrite(2, "x", 1);
    return ao_read(0, &c, 1) == 0 ? *(int*)arg : 1;
}

static void child(int threads) {
    int code = 7, other = 7, thread = 0, file = ao_open("many.aob");
    char head[4];
    if (threads && (thread = ao_thread_start(wait_for_end, &code)) < 0) ao_exit(2);
    int mine = wait_for_end(&code);
    if (threads && ao_thread_join(thread, &other) != 0) ao_exit(3);
    ao_exit(ao_read(file, head, 4) == 4 && head[0] == 'A' && head[1] == 'O' && other == 7 ? mine : 4);
}

/* Starts most children or as many as there can be, sees them all wait at once, lets them go: how many it were. */
static int round(const char* command, int most, int each) {
    int hold[2], ready[2], n = 0, up = 0, good = 0;
    char c;
    if (ao_pipe(hold) != 0 || ao_pipe(ready) != 0) return -1;
    while (n < most && (pids[n] = ao_spawn_with(command, hold[0], -1, ready[1])) > 0) n++;
    ao_close(hold[0]);
    ao_close(ready[1]);
    while (up < n * each && ao_read(ready[0], &c, 1) == 1) up++;
    int shown = 0, all = ao_processes(list, 300, 0);
    for (int i = 0; i < all; i++) for (int k = 0; k < n; k++) shown += (int)list[i].pid == pids[k];
    ao_close(hold[1]);
    for (int i = 0, status; i < n; i++) good += ao_waitpid(pids[i], &status, 0) == pids[i] && status == 7;
    ao_close(ready[0]);
    return up == n * each && shown == n && good == n ? n : -1;
}

void _start(void) {
    if (ao_argc() > 1) child(ao_argv(1)[0] == 't');
    check("hundred-with-threads", round("many.aob t", 100, 2) == 100);
    int n = round("many.aob c", 300, 1);
    check("until-it-is-full", n >= 230 && n < 256);
    check("and-again", round("many.aob c", 300, 1) == n);
    ao_println(failures ? "many done, failed" : "many done, failures: 0");
    ao_exit(0);
}
