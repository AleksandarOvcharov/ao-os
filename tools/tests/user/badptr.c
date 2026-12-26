/* Hostile user program: hands the kernel pointers it must refuse.
 * Build as an .aob with read-only text (it matters for the output-buffer checks):
 * (tools/tests/qemu_memory.py does).
 * Every line it prints must end in "ok". */
#include "ao.h"

static const char rodata[64] = "read-only";

static void check(const char* what, int ok) {
    ao_print(what);
    ao_println(ok ? " ok" : " FAIL");
}

#define KERNEL_ADDR   0x100000UL
/* Same page-table indices as a mapped buffer, but not a canonical address. */
#define NONCANONICAL(p) ((uint64_t)(p) | 0x0001000000000000UL)

/* AC, which would open all of this to the kernel if it kept it (SMAP) */
static void own_flag(void) { __asm__ volatile("pushfq; orq $0x40000, (%rsp); popfq"); }

/* badptr.aob flag: only the first call, for a kernel that forgets to open the memory itself */
void _start(void) {
    char buf[64];
    if (ao_argc() > 1) own_flag();
    check("sysinfo-valid", ao_sysinfo(buf, sizeof(buf)) > 0);
    uint64_t flags;
    own_flag();
    check("own-flags", ao_sysinfo(buf, sizeof(buf)) > 0);
    __asm__ volatile("pushfq; popq %0" : "=r"(flags) :: "memory");
    check("flags-kept", flags >> 18 & 1);
    __asm__ volatile("pushfq; andq $~0x40000, (%rsp); popfq");
    check("print-kernel", syscall(SYS_PRINT, KERNEL_ADDR, 0, 0) == -1);
    check("write-kernel", syscall(SYS_WRITE, KERNEL_ADDR, 16, 0) == -1);
    check("write-wrap", syscall(SYS_WRITE, (uint64_t)buf, 0xFFFFFFFFUL, 0) == -1);
    check("sysinfo-kernel", syscall(SYS_SYSINFO, KERNEL_ADDR, 32, 0) == -1);
    check("sysinfo-rodata", syscall(SYS_SYSINFO, (uint64_t)rodata, 32, 0) == -1);
    check("sysinfo-code", syscall(SYS_SYSINFO, (uint64_t)&_start, 32, 0) == -1);
    check("waitpid-kernel", syscall(SYS_WAITPID, 1, KERNEL_ADDR, 1) == -1);
    check("open-kernel", syscall(SYS_OPEN, KERNEL_ADDR, 0, 0) == -1);
    check("print-noncanon", syscall(SYS_PRINT, NONCANONICAL(buf), 0, 0) == -1);
    check("sysinfo-noncanon", syscall(SYS_SYSINFO, NONCANONICAL(buf), 32, 0) == -1);
    /* This program has no children: every PID, its own included, is refused. */
    int foreign = 0;
    for (int pid = 0; pid < 64; pid++)
        if (ao_waitpid(pid, 0, 1) != -1) foreign++;
    check("waitpid-foreign", foreign == 0);
    /* Sockets: kernel pointers, and numbers this program doesn't own. */
    uint32_t ip = 0;
    check("resolve-literal", ao_resolve("10.0.2.2", &ip) == 0 && ip == 0x0A000202U);
    check("resolve-kernel-name", syscall(SYS_RESOLVE, KERNEL_ADDR, (uint64_t)&ip, 0) == -1);
    check("resolve-kernel-out", syscall(SYS_RESOLVE, (uint64_t)"10.0.2.2", KERNEL_ADDR, 0) == -1);
    int stray = 0;
    for (int s = -1; s < 0x110; s++)
        if (ao_send(s, buf, 4) != -1 || ao_recv(s, buf, 4) != -1 || ao_sockclose(s) != -1) stray++;
    check("socket-foreign", stray == 0);
    int l = ao_listen(81);
    check("listen", l >= 0);
    check("listen-twice", ao_listen(81) < 0);
    check("accept-timeout", ao_accept(l, 10) == AO_NET_TIMEOUT);
    check("send-listener", ao_send(l, buf, 4) == -1);
    check("close-listener", ao_sockclose(l) == 0 && ao_accept(l, 1) == -1);
    int u = ao_udp_open(0);
    check("udp-open", u >= 0);
    check("udp-dhcp-port", ao_udp_open(68) < 0);
    ao_udp_msg_t msg = { 0x0A000202U, 9, 4, (void*)KERNEL_ADDR };
    check("sendto-kernel-data", syscall(SYS_SENDTO, (uint64_t)u, (uint64_t)&msg, 0) == -1);
    check("sendto-kernel-msg", syscall(SYS_SENDTO, (uint64_t)u, KERNEL_ADDR, 0) == -1);
    check("recvfrom-kernel-data", syscall(SYS_RECVFROM, (uint64_t)u, (uint64_t)&msg, 0) == -1);
    check("recvfrom-kernel-msg", syscall(SYS_RECVFROM, (uint64_t)u, KERNEL_ADDR, 0) == -1);
    check("udp-close", ao_sockclose(u) == 0 && ao_sendto(u, 0x0A000202U, 9, buf, 4) == -1);
    check("tls-kernel-host", syscall(SYS_TLSCONNECT, KERNEL_ADDR, 443, 0) == -1);
    check("tls-error-kernel", syscall(SYS_TLSERROR, KERNEL_ADDR, 32, 0) == -1);
    int tls_stray = 0;
    for (int s = 0x300; s < 0x304; s++)
        if (ao_send(s, buf, 4) != -1 || ao_sockclose(s) != -1) tls_stray++;
    check("tls-not-open", tls_stray == 0);
    ao_println("badptr done");
    ao_exit(0);
}
