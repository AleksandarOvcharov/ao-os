/* The programs that come with AO OS (apps/, carried in the kernel) */
#include "apps.h"
#include "klog.h"

/* Creates each program with create() (fat_create or ramfs_create). Returns how many were made. */
int apps_install(int (*create)(const char* name, const char* data, uint32_t size)) {
    int made = 0;
    for (int i = 0; i < app_count; i++) {
        if (create(apps[i].name, (const char*)apps[i].data, apps[i].size) == 0) made++;
        else klog_error("Could not create a bundled program");
    }
    return made;
}
