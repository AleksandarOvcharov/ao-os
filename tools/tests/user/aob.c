/* Program files: damaged ones are refused, old ones work, and a program can do what it said it needs.
 * tools/tests/qemu_memory.py builds it three times: aob.aob, full.aob (says nothing) and none.aob. */
#include "ao.h"

#ifdef NEEDS
AO_NEEDS(NEEDS);
#endif

static int failures;

static void check(const char* what, int ok) {
    if (!ok) failures++;
    ao_print(what);
    ao_println(ok ? " ok" : " FAIL");
}

static int status_of(const char* command) {
    int status = -1, pid = ao_spawn(command);
    return pid > 0 && ao_waitpid(pid, &status, 0) == pid ? status : -1;
}

/* What really works, each in every way there is */
static int can(void) {
    ao_dirent_t e;
    uint32_t ip = 0;
    int read = 0, write = 0, net = 0, fd;
    read += (fd = ao_open("crash.aob")) >= 0;
    ao_close(fd);
    read += ao_readdir(0, &e) == 1;
    read += ao_chdir("/") == 0;
    void* map = ao_mmap("crash.aob", 100);
    read += map != (void*)-1;
    ao_munmap(map);
    write += ao_write_file("made.txt", "x", 1) == 0;
    write += (fd = ao_open_mode("made.txt", AO_O_APPEND)) >= 0;
    ao_close(fd);
    write += (fd = ao_open_mode("made.txt", AO_O_WRITE)) >= 0;
    ao_close(fd);
    write += ao_unlink("made.txt") == 0;
    write += ao_mkdir("made") == 0;
    write += ao_rmdir("made") == 0;
    net += (fd = ao_udp_open(0)) >= 0;
    ao_sockclose(fd);
    net += (fd = ao_listen(82)) >= 0;
    ao_sockclose(fd);
    net += ao_resolve("10.0.2.2", &ip) == 0;
    int start = status_of("crash.aob ud") == 134;
    if ((ao_shared("aob", 1) != (void*)-1) != start) return 99;
    if ((read && read != 4) || (write && write != 6) || (net && net != 3)) return 99;       /* only some ways are closed */
    return (read ? AO_READ : 0) | (write ? AO_WRITE : 0) | (start ? AO_START : 0) | (net ? AO_NET : 0);
}

static const char* pointers[] = { "one", "two" };       /* words with an address in them */

void _start(void) {
    int now = can();
    if (ao_strcmp(ao_argv(0), "aob.aob") != 0) {
        char text[12];
        ao_itoa(now, text);
        ao_print("can ");
        ao_println(text);
        ao_exit(now);
    }
    check("needs", now == (AO_READ | AO_START));
    check("child-has-no-more", status_of("full.aob") == (AO_READ | AO_START));
    check("needs-nothing", status_of("none.aob") == 0);
    static const char* bad[] = { "magic", "version", "short", "norel", "outside", "order", "odd", "unknown", "empty" };
    for (int i = 0; i < 9; i++) check(bad[i], ao_spawn(bad[i]) == -1);
    check("undamaged", status_of("good ud") == 134);
    check("version-2", status_of("old ud") == 134);
    check("pointers", !ao_strcmp(pointers[ao_argc() - 1], "one") && !ao_strcmp(pointers[ao_argc()], "two"));
    ao_print("aob done, failures: ");
    ao_putchar((char)('0' + failures));
    ao_putchar('\n');
    ao_exit(0);
}
