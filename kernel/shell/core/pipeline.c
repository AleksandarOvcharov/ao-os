/* `left | right`. */
#include "shell_internal.h"
#include "aob.h"
#include "pipe.h"
#include "process.h"

/* True if the first whitespace-delimited token of `s` ends in ".aob". Shell
 * builtins (ls, cat, ...) can't be on either side of a pipe - they aren't
 * separate processes, so there's nothing real for a kernel pipe to connect. */
static int shell_is_pipeable(const char* s, size_t name_len) {
    return name_len > 4 && strncmp(s + name_len - 4, ".aob", 4) == 0;
}

/* Runs `left | right`: creates a pipe, spawns both sides detached (so
 * neither call blocks here before the other is even running) with stdio
 * wired to the pipe, then waits for both - left first, since pipe.c's
 * pipe_close_*_end() is called immediately on process exit/terminate (not
 * only once reaped), so waiting on left first can never deadlock against
 * right exiting first either. */
void shell_run_pipeline(char* left, char* right) {
    while (*left == ' ') left++;
    size_t llen = strlen(left);
    while (llen > 0 && left[llen - 1] == ' ') left[--llen] = '\0';

    while (*right == ' ') right++;
    size_t rlen = strlen(right);
    while (rlen > 0 && right[rlen - 1] == ' ') right[--rlen] = '\0';

    if (llen == 0 || rlen == 0) {
        shell_error("Usage: cmd1.aob | cmd2.aob\n", 0);
        return;
    }

    if (right[rlen - 1] == '&') {
        shell_error("Error: backgrounding a pipeline isn't supported (no 'cmd1 | cmd2 &')\n", 0);
        return;
    }

    size_t lname_len = 0;
    while (lname_len < llen && left[lname_len] != ' ') lname_len++;
    size_t rname_len = 0;
    while (rname_len < rlen && right[rname_len] != ' ') rname_len++;

    if (!shell_is_pipeable(left, lname_len) || !shell_is_pipeable(right, rname_len)) {
        shell_error("Error: pipes only connect .aob programs, not shell builtins\n", 0);
        return;
    }
    if (lname_len >= 256 || rname_len >= 256) {
        shell_error("Error: filename too long\n", 0);
        return;
    }

    char left_name[256], right_name[256];
    memcpy(left_name, left, lname_len);
    left_name[lname_len] = '\0';
    memcpy(right_name, right, rname_len);
    right_name[rname_len] = '\0';

    int pidx = pipe_create();
    if (pidx < 0) {
        shell_error("Error: no free pipes\n", 0);
        return;
    }

    int pid1 = aob_spawn(left_name, left, 1, -1, pidx);
    if (pid1 <= 0) {
        shell_error("Error: failed to start left side of pipeline\n", 0);
        pipe_close_write_end(pidx);
        pipe_close_read_end(pidx);
        return;
    }

    int pid2 = aob_spawn(right_name, right, 1, pidx, -1);
    if (pid2 <= 0) {
        shell_error("Error: failed to start right side of pipeline\n", 0);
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
