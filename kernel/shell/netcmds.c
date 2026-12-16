/* Shell commands for the network stack: ifconfig, dhcp, nslookup, wget. */
#include "commands.h"
#include "vga.h"
#include "string.h"
#include "net.h"
#include "fs.h"

#define WGET_PRINT_LIMIT 8192

static void put_u32(uint32_t n) {
    char tmp[12];
    int i = 0;
    if (n == 0) tmp[i++] = '0';
    while (n) { tmp[i++] = (char)('0' + n % 10); n /= 10; }
    while (i) terminal_putchar(tmp[--i]);
}

static void put_ip(uint32_t ip) {
    for (int i = 3; i >= 0; i--) {
        put_u32((ip >> (i * 8)) & 0xFF);
        if (i) terminal_putchar('.');
    }
}

static void put_mac(const uint8_t* m) {
    const char* h = "0123456789abcdef";
    for (int i = 0; i < 6; i++) {
        if (i) terminal_putchar(':');
        terminal_putchar(h[m[i] >> 4]);
        terminal_putchar(h[m[i] & 15]);
    }
}

void cmd_ifconfig(void) {
    const net_status_t* s = net_get_status();
    const net_config_t* c = net_get_config();
    if (s->driver == NET_DRIVER_NONE) { terminal_writestring("No network device\n"); return; }
    terminal_writestring("eth0   driver: ");
    terminal_writestring(net_driver_name(s->driver));
    terminal_writestring("\n       mac:     ");
    put_mac(s->mac);
    terminal_writestring("\n");
    if (!c->configured) { terminal_writestring("       not configured (try: dhcp)\n"); return; }
    terminal_writestring("       ip:      "); put_ip(c->ip);
    terminal_writestring(c->dhcp ? "  (DHCP)\n" : "  (static fallback)\n");
    terminal_writestring("       netmask: "); put_ip(c->mask);
    terminal_writestring("\n       gateway: "); put_ip(c->gateway);
    terminal_writestring("\n       dns:     "); put_ip(c->dns);
    if (c->dhcp) {
        terminal_writestring("\n       lease:   ");
        if (c->lease_left == 0xFFFFFFFFu) terminal_writestring("infinite");
        else { put_u32(c->lease_left); terminal_writestring(" s left"); }
    }
    terminal_writestring("\n");
}

void cmd_dhcp(void) {
    terminal_writestring("Requesting lease...\n");
    int r = net_dhcp_start();
    if (r == 1) { terminal_writestring("Lease acquired\n"); cmd_ifconfig(); }
    else if (r == 0) terminal_writestring("No DHCP server answered; configuration unchanged\n");
    else terminal_writestring("No supported network device\n");
}

void cmd_nslookup(const char* args) {
    if (!args || !*args) { terminal_writestring("Usage: nslookup <host>\n"); return; }
    uint32_t ip = 0;
    int r = net_dns_resolve(args, &ip);
    if (r == 1) {
        terminal_writestring(args);
        terminal_writestring(" -> ");
        put_ip(ip);
        terminal_writestring("\n");
    } else if (r == 0) {
        terminal_writestring("Could not resolve ");
        terminal_writestring(args);
        terminal_writestring("\n");
    } else {
        terminal_writestring("No supported network device\n");
    }
}

typedef struct {
    int save;
    char* buf;
    uint32_t cap, len;
    uint32_t printed;
    int truncated;
} wget_ctx_t;

static char save_buf[FS_MAX_FILESIZE];

static void wget_sink(void* vctx, const uint8_t* d, uint32_t n) {
    wget_ctx_t* c = (wget_ctx_t*)vctx;
    if (c->save) {
        uint32_t room = c->cap - c->len;
        uint32_t take = n < room ? n : room;
        memcpy(c->buf + c->len, d, take);
        c->len += take;
        if (take < n) c->truncated = 1;
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        if (c->printed >= WGET_PRINT_LIMIT) { c->truncated = 1; return; }
        char ch = (char)d[i];
        if (ch == '\r') continue;
        if (ch != '\n' && ch != '\t' && (ch < 32 || ch > 126)) ch = '.';
        terminal_putchar(ch);
        c->printed++;
    }
}

void cmd_wget(const char* args) {
    if (!args || !*args) { terminal_writestring("Usage: wget <url> [file]\n"); return; }

    char url[200], file[FS_MAX_FILENAME];
    int i = 0, j = 0;
    while (args[i] && args[i] != ' ' && j < (int)sizeof(url) - 1) url[j++] = args[i++];
    url[j] = '\0';
    while (args[i] == ' ') i++;
    j = 0;
    while (args[i] && args[i] != ' ' && j < (int)sizeof(file) - 1) file[j++] = args[i++];
    file[j] = '\0';

    wget_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.save = file[0] != '\0';
    ctx.buf = save_buf;
    ctx.cap = sizeof(save_buf);

    net_http_result_t res;
    int st = net_http_get(url, wget_sink, &ctx, &res);

    if (!ctx.save) terminal_writestring("\n");
    if (st < 0) {
        terminal_writestring("wget failed: ");
        switch (st) {
        case NET_HTTP_ERR_URL:       terminal_writestring("bad URL"); break;
        case NET_HTTP_ERR_HTTPS:
            terminal_writestring("HTTPS is not supported (AO OS has no TLS) - ");
            terminal_writestring(res.final_url);
            break;
        case NET_HTTP_ERR_DNS:       terminal_writestring("could not resolve host"); break;
        case NET_HTTP_ERR_CONNECT:   terminal_writestring("could not connect"); break;
        case NET_HTTP_ERR_SEND:      terminal_writestring("send failed"); break;
        case NET_HTTP_ERR_TIMEOUT:   terminal_writestring("timed out"); break;
        case NET_HTTP_ERR_PROTOCOL:  terminal_writestring("bad HTTP response"); break;
        case NET_HTTP_ERR_REDIRECTS: terminal_writestring("too many redirects"); break;
        case NET_HTTP_ERR_TRUNCATED: terminal_writestring("connection closed before the full body arrived"); break;
        default:                     terminal_writestring("error"); break;
        }
        terminal_writestring("\n");
        return;
    }

    terminal_writestring("HTTP ");
    put_u32((uint32_t)st);
    terminal_writestring(", ");
    put_u32(res.body_bytes);
    terminal_writestring(" bytes from ");
    put_ip(res.server_ip);
    terminal_writestring(" (");
    terminal_writestring(res.final_url);
    terminal_writestring(")\n");

    if (ctx.save) {
        if (fs_create(file, save_buf, ctx.len) == 0) {
            terminal_writestring("Saved ");
            put_u32(ctx.len);
            terminal_writestring(" bytes to ");
            terminal_writestring(file);
            terminal_writestring("\n");
        } else {
            terminal_writestring("Could not write the file (filesystem full or bad name)\n");
        }
    }
    if (ctx.truncated) {
        terminal_writestring(ctx.save ? "[file truncated to the filesystem's max file size]\n"
                                      : "[output truncated - use: wget <url> <file>]\n");
    }
}
