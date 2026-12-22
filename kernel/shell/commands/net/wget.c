/* wget: fetch a URL and show or save it. */
#include "../commands_internal.h"
#include "tls.h"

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

/* shortcut: a download is kept in memory until it is whole, up to 1 MiB; write it in pieces for more. */
static char save_buf[0x100000];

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
        case NET_HTTP_ERR_TLS:
            terminal_writestring("TLS: ");
            terminal_writestring(tls_error());
            terminal_writestring(" - ");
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
        terminal_writestring(ctx.save ? "[file truncated at 1 MiB]\n"
                                      : "[output truncated - use: wget <url> <file>]\n");
    }
}
