/* service.aob: programs that run in the background from the start, and again when they fail.
 *
 * "service run" is the manager; the system starts it if there is a /etc/services.cfg, with a line for each
 * service: a name and its command. The other uses ask the manager, through memory they share with it. */
#include "ao.h"
#include "stdio.h"
#include "string.h"

#define MOST 16
#define SECOND 100
#define FAILURES 5              /* in a row, each within ten seconds of its start: then it stays off */

enum { FREE, WRITING, ASKED, ANSWERED };
typedef struct {
    volatile uint32_t manager;  /* it is there */
    volatile uint32_t state;
    char request[48], answer[2048];
} shared_t;

typedef enum { OFF, RUNNING, STOPPING, WAITING, DONE, FAILED } state_t;
static const char* const states[] = { "off", "running", "stopping", "waiting", "done", "failed" };

typedef struct {
    char name[24], command[200];
    state_t state;
    int pid, again, failures, restarts, status;
    int since;                  /* when it started, was told to stop, or failed */
} service_t;
static service_t services[MOST];
static int count;

static void start(service_t* s, int log_mode) {
    char log[40];
    snprintf(log, sizeof log, "/tmp/%s.log", s->name);
    int out = ao_open_mode(log, log_mode);
    s->pid = ao_spawn_with(s->command, -1, out, out);
    if (out >= 0) ao_close(out);
    s->state = s->pid > 0 ? RUNNING : FAILED;
    s->status = -1;
    s->since = ao_uptime();
}

static void stop(service_t* s, int again) {
    s->again = again;
    if (s->state == RUNNING) {
        s->state = STOPPING;
        s->since = ao_uptime();
        ao_kill(s->pid, SIGTERM);
    } else if (s->state != STOPPING) s->state = OFF;
}

static void ended(service_t* s, int status) {
    int now = ao_uptime(), quick = now - s->since < 10 * SECOND;
    s->status = status;
    s->pid = 0;
    if (s->state == STOPPING) s->state = OFF;
    else if (status == 0) s->state = DONE;
    else {
        s->failures = quick ? s->failures + 1 : 1;
        s->state = s->failures < FAILURES ? WAITING : FAILED;
    }
    s->since = now;
    if (s->state == OFF && s->again) start(s, AO_O_WRITE);
}

/* What is due: a second after a failure it starts again, two after a request to stop it is ended. */
static void look_after(service_t* s) {
    int passed = ao_uptime() - s->since;
    if (s->state == WAITING && passed >= SECOND) { s->restarts++; start(s, AO_O_APPEND); }
    if (s->state == STOPPING && passed >= 2 * SECOND) ao_kill(s->pid, SIGKILL);
}

static void answer(const char* request, char* out, size_t room) {
    const char* name = strchr(request, ' ');
    if (!name) {
        size_t n = (size_t)snprintf(out, room, "%-16s %-9s %5s %8s  %s\n", "SERVICE", "STATE", "PID", "RESTARTS", "COMMAND");
        for (service_t* s = services; s < services + count && n < room; s++)
            n += (size_t)snprintf(out + n, room - n, "%-16s %-9s %5d %8d  %.40s\n", s->name, states[s->state], s->pid, s->restarts, s->command);
        return;
    }
    service_t* s = services;
    while (s < services + count && strcmp(s->name, name + 1)) s++;
    int starts = !strncmp(request, "start ", 6), again = !strncmp(request, "restart ", 8);
    if (s == services + count) { snprintf(out, room, "There is no service %s.\n", name + 1); return; }
    if (starts || again) s->failures = 0;
    if (again) stop(s, 1);
    if (!starts && !again) stop(s, 0);
    if (starts && s->state == STOPPING) s->again = 1;
    else if ((starts || again) && s->state != RUNNING && s->state != STOPPING) start(s, AO_O_WRITE);
    snprintf(out, room, "%s: %s\n", s->name, states[s->state]);
}

static void read_config(void) {
    static char text[8192];
    int fd = ao_open("/etc/services.cfg"), n = 0, got;
    while (fd >= 0 && n < (int)sizeof text - 1 && (got = ao_read(fd, text + n, (uint32_t)((int)sizeof text - 1 - n))) > 0) n += got;
    for (char *line = text, *next; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = '\0';
        char *end = strchr(line, '\r'), *command = strchr(line, ' ');
        if (end) *end = '\0';
        if (!*line || *line == '#') continue;
        service_t* s = &services[count];
        if (command) *command++ = '\0';
        if (!command || !*command || strchr(line, '/') || strlen(line) >= sizeof s->name || strlen(command) >= sizeof s->command || count == MOST) {
            printf("service: /etc/services.cfg: %s is not a service\n", line);
            continue;
        }
        strcpy(s->name, line);
        strcpy(s->command, command);
        count++;
    }
    if (fd >= 0) ao_close(fd);
}

static int manage(shared_t* with) {
    if (!__sync_bool_compare_and_swap(&with->manager, 0, 1)) { puts("service: it runs already"); return 1; }
    read_config();
    for (int i = 0; i < count; i++) start(&services[i], AO_O_WRITE);
    int busy_since = ao_uptime();
    for (;;) {
        int status, pid;
        while ((pid = ao_waitpid(-1, &status, 1)) > 0)
            for (int i = 0; i < count; i++) if (services[i].pid == pid) ended(&services[i], status);
        for (int i = 0; i < count; i++) look_after(&services[i]);

        uint32_t state = with->state;
        if (state == ASKED) {
            char request[sizeof with->request], text[sizeof with->answer];
            memcpy(request, with->request, sizeof request);
            request[sizeof request - 1] = '\0';
            answer(request, text, sizeof text);
            memcpy(with->answer, text, sizeof text);
            state = with->state = ANSWERED;
            ao_wake(&with->state, 8);
        }
        if (state == FREE) busy_since = ao_uptime();
        else if (ao_uptime() - busy_since > 5 * SECOND) {       /* who asked has ended meanwhile */
            with->state = FREE;
            ao_wake(&with->state, 8);
        }
        ao_wait(&with->state, state, SECOND / 5);
    }
}

/* Waits until the state is wanted; 0 when that takes too long. */
static int wait_for(shared_t* with, uint32_t wanted) {
    for (int began = ao_uptime(); ao_uptime() - began < 8 * SECOND; ) {
        uint32_t now = with->state;
        if (now == wanted) return 1;
        ao_wait(&with->state, now, SECOND);
    }
    return 0;
}

static int ask(shared_t* with, const char* what, const char* name) {
    if (!with->manager) { puts("The service manager does not run. The system starts it if there is a /etc/services.cfg."); return 1; }
    do if (!wait_for(with, FREE)) { puts("The service manager does not answer."); return 1; }
    while (!__sync_bool_compare_and_swap(&with->state, FREE, WRITING));
    snprintf(with->request, sizeof with->request, "%s%s%s", what, *name ? " " : "", name);
    with->state = ASKED;
    ao_wake(&with->state, 8);
    if (!wait_for(with, ANSWERED)) { puts("The service manager does not answer."); return 1; }
    printf("%.*s", (int)sizeof with->answer, with->answer);
    with->state = FREE;
    ao_wake(&with->state, 8);
    return 0;
}

AO_NEEDS(AO_READ | AO_WRITE | AO_START | AO_NET);       /* a service has no more rights than its manager */

int main(int argc, char** argv) {
    const char* what = argc > 1 ? argv[1] : "list";
    int named = !strcmp(what, "start") || !strcmp(what, "stop") || !strcmp(what, "restart");
    if (argc != (named ? 3 : argc > 1 ? 2 : 1) || (!named && strcmp(what, "list") && strcmp(what, "run"))) {
        puts("Usage: service [list | start NAME | stop NAME | restart NAME]");
        return 1;
    }
    shared_t* with = ao_shared("services", sizeof *with);
    if (with == (void*)-1) { puts("service: not enough memory"); return 1; }
    return !strcmp(what, "run") ? manage(with) : ask(with, what, named ? argv[2] : "");
}
