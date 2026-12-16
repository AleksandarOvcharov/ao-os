/* Parent/child and signals, run inside AO OS: "family.elf" prints one line per
 * check; "family.elf wait" just waits for Ctrl+C. */
#include "ao.h"

static volatile int got_child, got_usr1;
static void on_child(int sig) { (void)sig; got_child++; }
static void on_usr1(int sig) { got_usr1 = sig; }

static void check(const char* name, int ok) {
    ao_print(name);
    ao_println(ok ? " ok" : " FAIL");
}

static int run(const char* cmd, int* status) {
    int pid = ao_spawn(cmd);
    return pid > 0 && ao_waitpid(pid, status, 0) == pid ? pid : -1;
}

void _start(void) {
    const char* mode = ao_argc() > 1 ? ao_argv(1) : "";
    int status = 0;

    if (ao_strcmp(mode, "child") == 0) ao_exit(ao_getppid());
    if (ao_strcmp(mode, "bogus") == 0) { syscall(SYS_SIGRETURN, 0, 0, 0); ao_exit(0); }
    if (ao_strcmp(mode, "spin") == 0) for (;;) { }          /* only user code */
    if (ao_strcmp(mode, "sleep") == 0) for (;;) ao_sleep_ticks(100);
    if (ao_strcmp(mode, "orphan") == 0) { ao_spawn("family.elf sleep"); ao_exit(0); }
    if (ao_strcmp(mode, "wait") == 0) {
        ao_println("waiting for Ctrl+C");
        run("family.elf sleep", &status);                    /* Ctrl+C hits the child */
        check("ctrl-c-child", status == 128 + SIGINT);
        for (;;) ao_sleep_ticks(100);                        /* and then us */
    }

    check("spawn-wait", run("family.elf child", &status) > 0 && status == ao_getpid());
    check("no-such-file", ao_spawn("nothing.elf") == -1);
    check("no-child", ao_waitpid(-1, 0, 0) == -1 && ao_waitpid(ao_getpid(), 0, 1) == -1);
    check("kill-foreign", ao_kill(12345, SIGKILL) == -1);

    ao_signal(SIGCHLD, on_child);
    int a = ao_spawn("family.elf child"), b = ao_spawn("family.elf child");
    int first = ao_waitpid(-1, &status, 0), second = ao_waitpid(-1, &status, 0);
    check("wait-any", a > 0 && b > 0 && first + second == a + b && first != second);
    check("sigchld", got_child > 0);
    ao_signal(SIGCHLD, SIG_DFL);

    int spin = ao_spawn("family.elf spin");
    check("running", ao_waitpid(spin, 0, 1) == 0);
    check("kill-spinning", ao_kill(spin, SIGTERM) == 0 && ao_waitpid(spin, &status, 0) == spin &&
                           status == 128 + SIGTERM);
    int nap = ao_spawn("family.elf sleep");
    ao_sleep_ticks(20);
    check("kill-sleeping", ao_kill(nap, SIGKILL) == 0 && ao_waitpid(nap, &status, 0) == nap &&
                           status == 128 + SIGKILL);

    /* The handler runs and everything around it survives. */
    volatile int before = 41;
    register long keep __asm__("r15") = 1234567;
    __asm__ volatile("" : "+r"(keep));
    check("set-handler", ao_signal(SIGUSR1, on_usr1) == 0 && ao_signal(SIGKILL, on_usr1) == -1);
    ao_kill(ao_getpid(), SIGUSR1);
    __asm__ volatile("" : "+r"(keep));
    check("handler", got_usr1 == SIGUSR1 && before == 41 && keep == 1234567);
    got_usr1 = 0;
    ao_kill(ao_getpid(), SIGUSR1);
    check("handler-again", got_usr1 == SIGUSR1);
    ao_signal(SIGTERM, SIG_IGN);
    ao_kill(ao_getpid(), SIGTERM);
    check("ignore", 1);

    check("kernel-handler", syscall(SYS_SIGNAL, SIGUSR2, 0x100000, 0x100000) == -1);
    check("stray-sigreturn", run("family.elf bogus", &status) > 0 && status == 128 + SIGKILL);
    check("orphan", run("family.elf orphan", &status) > 0);
    ao_println("family done");
    ao_exit(0);
}
