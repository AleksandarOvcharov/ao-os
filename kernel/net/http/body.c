/* Response body: Content-Length and chunked decoding. */
#include "http_internal.h"

static void emit(body_t* b, const uint8_t* d, uint32_t n) {
    if (!n) return;
    b->delivered += n;
    if (b->deliver && b->sink) b->sink(b->ctx, d, n);
}

void body_feed(body_t* b, const uint8_t* d, uint32_t n) {
    if (!b->chunked) {
        if (b->remaining >= 0) {
            if ((int32_t)n > b->remaining) n = (uint32_t)b->remaining;
            b->remaining -= (int32_t)n;
            if (b->remaining == 0) b->done = 1;
        }
        emit(b, d, n);
        return;
    }
    uint32_t i = 0;
    while (i < n && b->cs != CS_DONE) {
        switch (b->cs) {
        case CS_SIZE: {
            uint8_t c = d[i++];
            if (c == '\n') {
                if (b->have_digit && b->size_acc == 0) { b->cs = CS_DONE; b->done = 1; }
                else if (b->have_digit) { b->chunk_left = b->size_acc; b->cs = CS_DATA; }
                b->size_acc = 0; b->have_digit = 0; b->in_ext = 0;
            } else if (c == ';') b->in_ext = 1;
            else if (!b->in_ext) {
                int v = (c >= '0' && c <= '9') ? c - '0' :
                        (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
                        (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
                if (v >= 0) { b->size_acc = (b->size_acc << 4) | (uint32_t)v; b->have_digit = 1; }
            }
            break;
        }
        case CS_DATA: {
            uint32_t take = n - i < b->chunk_left ? n - i : b->chunk_left;
            emit(b, d + i, take);
            i += take;
            b->chunk_left -= take;
            if (b->chunk_left == 0) b->cs = CS_CRLF;
            break;
        }
        case CS_CRLF:
            if (d[i++] == '\n') b->cs = CS_SIZE;
            break;
        default: i = n; break;
        }
    }
}
