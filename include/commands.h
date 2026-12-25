#ifndef COMMANDS_H
#define COMMANDS_H

#include <stdint.h>

void cmd_help(void);
void cmd_clear(void);
void cmd_aode(const char* args);
void cmd_echo(const char* args);
void cmd_about(void);
void cmd_reboot(void);
void cmd_shutdown(void);
void cmd_color(const char* args);
void cmd_kernel(const char* args);
void cmd_mem(void);
void cmd_uptime(void);
void cmd_sysinfo(void);
void cmd_diskinfo(void);
void cmd_netstat(void);
void cmd_ping(const char* args);
void cmd_netconf(void);
void cmd_dhcp(void);
void cmd_nslookup(const char* args);
void cmd_firewall(const char* args);
void firewall_start(void);
void cmd_wget(const char* args);
void cmd_udp_send(const char* args);
void cmd_udp_listen(void);
void cmd_tcp_connect(const char* args);
void cmd_tcp_send(const char* args);
void cmd_tcp_recv(void);
void cmd_tcp_close(void);
void cmd_tcp_status(void);
void cmd_sconsole(const char* args);
void cmd_ls(const char* args);
void cmd_cat(const char* args);
void cmd_write(const char* args);
void cmd_rm(const char* args);
void cmd_touch(const char* args);
void cmd_edit(const char* args);
void cmd_checkfs(void);
void cmd_mount(const char* args);
void cmd_umount(const char* args);
void cmd_mounts(void);
void cmd_lsusb(void);
void print_uint32(uint32_t n);
void cmd_install(void);
void cmd_mkdir(const char* args);
void cmd_rmdir(const char* args);
void cmd_cd(const char* args);
void cmd_pwd(void);
void cmd_divan(void);
void cmd_cp(const char* args);
void cmd_mv(const char* args);
void cmd_rename(const char* args);
void cmd_which(const char* args);
void cmd_tree(void);
void cmd_date(void);
void cmd_hexdump(const char* args);
void cmd_wc(const char* args);
void cmd_head(const char* args);
void cmd_sleep(const char* args);
void cmd_history(void);
void cmd_keyb(const char* args);
void cmd_neofetch(void);
void cmd_calc(const char* args);
void cmd_waitpid(const char* args);
void cmd_ps(void);
void cmd_reap(void);
void cmd_kill(const char* args);
void cmd_user(const char* args);
void cmd_passwd(const char* args);
void cmd_logout(void);
void cmd_whoami(void);
void cmd_stat(const char* args);
void cmd_chmod(const char* args);
void cmd_chown(const char* args);

#endif
