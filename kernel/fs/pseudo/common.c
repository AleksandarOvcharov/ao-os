/* Stubs for read-only filesystems. */
#include "../fs_internal.h"

int readonly_fail(const char* path, const char* data, uint32_t size) {
    (void)path; (void)data; (void)size; return -1;
}

int path_fail(const char* path) { (void)path; return -1; }

/* A filesystem without folders: only its root can be entered. */
int chdir_flat(const char* path) { return strcmp(path, "/") == 0 ? 0 : -1; }
