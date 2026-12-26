/* The threads that are ready: a queue for each processor. One that has less to do than another takes from there, so
 * no thread waits while a processor has nothing to do, and all get their turns. */
#include "process_internal.h"
#include "apic.h"
#include "entropy.h"

static process_t* take(cpu_t* cpu) {
    uint64_t flags = spin_lock(&cpu->queue);
    process_t* t = cpu->first;
    if (t) {
        cpu->first = t->next;
        if (!t->next) cpu->last = 0;
        cpu->ready--;
    }
    spin_unlock(&cpu->queue, flags);
    return t;
}

/* The next one for this processor, or 0. */
process_t* queue_next(void) {
    for (;;) {
        cpu_t *me = this_cpu(), *from = me;
        for (int i = 0; i < cpu_count; i++) if (cpus[i].ready > from->ready) from = &cpus[i];
        if (!from->ready) return 0;
        process_t* t = take(from);
        if (t) return t;                        /* else another was faster */
    }
}

int process_others_ready(void) {
    for (int i = 0; i < cpu_count; i++) if (cpus[i].ready) return 1;
    return 0;
}

static int wake(int i, int me) {
    if (!cpus[i].asleep || !__sync_lock_test_and_set(&cpus[i].asleep, 0)) return 0;
    if (i != me) apic_send(cpus[i].apic_id, VECTOR_NUDGE);      /* this one is in an interrupt, and looks after it */
    return 1;
}

/* t is ready, nobody runs it, and the caller has its lock. */
void queue_add(process_t* t) {
    int me = cpu_id(), to = cpus[me].asleep ? me : t->cpu;
    for (int i = 0; i < cpu_count && !cpus[to].asleep; i++) if (cpus[i].asleep) to = i;
    if (t->urgent && !cpus[to].asleep) {
        to = me;
        cpus[me].hurry = 1;
    }
    cpu_t* cpu = &cpus[to];
    uint64_t flags = spin_lock(&cpu->queue);
    t->next = t->urgent ? cpu->first : 0;
    if (!cpu->first) cpu->first = cpu->last = t;
    else if (t->urgent) cpu->first = t;
    else { cpu->last->next = t; cpu->last = t; }
    cpu->ready++;
    spin_unlock(&cpu->queue, flags);

    /* One that goes to sleep says so and then looks at the queues; we filled one and then look who sleeps (cpu_halt()). */
    __sync_synchronize();
    for (int i = 0, done = wake(to, me); i < cpu_count && !done; i++) done = wake(i, me);
}
