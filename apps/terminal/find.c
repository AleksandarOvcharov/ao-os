/* find.aob <text>: every file and folder below this one whose name contains text. */
#include "ao.h"

static char path[512];
static int found;

static int contains(const char* s, const char* pat) {
    for (; *s; s++) {
        const char *a = s, *b = pat;
        while (*a && *b && (*a | 32) == (*b | 32)) { a++; b++; }
        if (!*b) return 1;
    }
    return 0;
}

static void walk(const char* text, int len, int depth) {
    ao_dirent_t e;
    for (uint32_t i = 0; ao_readdir(i, &e) == 1; i++) {
        if (ao_strcmp(e.name, ".") == 0 || ao_strcmp(e.name, "..") == 0) continue;
        int n = (int)ao_strlen(e.name);
        if (len + n + 2 > (int)sizeof path) continue;
        ao_strcpy(path + len, e.name);
        if (contains(e.name, text)) { ao_println(path); found = 1; }
        if (e.is_dir && depth < 8 && ao_chdir(e.name) == 0) {
            path[len + n] = '/';
            walk(text, len + n + 1, depth + 1);
            ao_chdir("..");
        }
    }
}

AO_NEEDS(AO_READ);

void _start(void) {
    if (ao_argc() < 2) {
        ao_println("usage: find.aob <text>");
        ao_exit(2);
    }
    walk(ao_argv(1), 0, 0);
    ao_exit(found ? 0 : 1);
}
