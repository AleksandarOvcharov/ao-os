#include "reader.h"

/* The end of the element: the place after "</name ... >", or -1. */
int find_end(int at, slice_t name) {
    for (; at + 2 + name.n <= reader.raw_size; at++) {
        if (reader.raw[at] != '<' || reader.raw[at + 1] != '/') continue;
        int i = 0;
        while (i < name.n && (reader.raw[at + 2 + i] | 32) == (name.at[i] | 32)) i++;
        if (i < name.n) continue;
        while (at < reader.raw_size && reader.raw[at] != '>') at++;
        return at < reader.raw_size ? at + 1 : at;
    }
    return -1;
}

/* The next attribute from *at on; 0 at the end of the tag, where *at is after its '>'. */
static int attribute(int* at, slice_t* name, slice_t* value) {
    int i = *at;
    while (i < reader.raw_size && (is_space(reader.raw[i]) || reader.raw[i] == '/')) i++;
    if (i >= reader.raw_size || reader.raw[i] == '>') { *at = i < reader.raw_size ? i + 1 : i; return 0; }
    name->at = reader.raw + i;
    int start = i++;
    while (i < reader.raw_size && !is_space(reader.raw[i]) && reader.raw[i] != '=' && reader.raw[i] != '>' && reader.raw[i] != '/') i++;
    name->n = i - start;
    value->at = reader.raw + i;
    value->n = 0;
    int after = i;
    while (after < reader.raw_size && is_space(reader.raw[after])) after++;
    if (after < reader.raw_size && reader.raw[after] == '=') {
        i = after + 1;
        while (i < reader.raw_size && is_space(reader.raw[i])) i++;
        char quote = i < reader.raw_size && (reader.raw[i] == '"' || reader.raw[i] == '\'') ? reader.raw[i++] : 0;
        value->at = reader.raw + i;
        start = i;
        while (i < reader.raw_size && (quote ? reader.raw[i] != quote : !is_space(reader.raw[i]) && reader.raw[i] != '>')) i++;
        value->n = i - start;
        if (quote && i < reader.raw_size) i++;
    }
    *at = i;
    return 1;
}

/* The attributes from *at on, to the end of the tag. */
tag_t attributes_of(int* at) {
    tag_t t;
    slice_t what, value;
    ao_memset(&t, 0, sizeof t);
    while (attribute(at, &what, &value)) {
        if (same(what, "href")) t.href = value;
        else if (same(what, "alt")) t.alt = value;
        else if (same(what, "type")) t.type = value;
        else if (same(what, "value")) t.value = value;
        else if (same(what, "action")) t.action = value;
        else if (same(what, "method")) t.method = value;
        else if (same(what, "enctype")) t.enctype = value;
        else if (same(what, "placeholder")) t.hint = value;
        else if (same(what, "checked") || same(what, "selected")) t.on = 1;
        else if (same(what, "disabled")) t.disabled = 1;
        else if (same(what, "id") || same(what, "name")) {
            if (same(what, "name")) t.name = value;
            const char* w = reader.wanted;
            int k = 0;
            for (uint32_t u, v; k < value.n && *w; ) {
                k += decode(value.at + k, value.n - k, &u);
                w += utf8_next(w, UTF8_MAX, &v);
                if (u != v) { k = -1; break; }
            }
            t.found |= reader.wanted[0] && k == value.n && !*w;
        }
    }
    return t;
}
