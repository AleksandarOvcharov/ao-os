/* The volumes of a disk, with or without a partition table. */
#include "partition.h"
#include "disk.h"
#include "gpt.h"
#include "string.h"

int partition_find(uint32_t disk, int (*mount)(uint32_t disk, uint32_t start, int kind)) {
    uint8_t sector[512];
    disk_select(disk);
    if (mount(disk, 0, PARTITION_NONE) == 0) return 0;
    if (disk_read_sector(0, sector) != 0 || sector[510] != 0x55 || sector[511] != 0xAA) return -1;
    for (const uint8_t* p = sector + 446; p < sector + 510; p += 16) {
        uint32_t start;
        memcpy(&start, p + 8, 4);
        if (p[4] && p[4] != PARTITION_GPT && start && mount(disk, start, p[4]) == 0) return 0;
    }
    int n = gpt_open();
    for (int efi = 0; efi < 2; efi++)            /* the firmware's own partition, which is often the first, only if there is no other */
        for (int i = 0; i < n; i++) {
            uint32_t start, sectors;
            if (gpt_is_efi(i) == efi && gpt_partition(i, &start, &sectors) == 0 && mount(disk, start, PARTITION_GPT) == 0) return 0;
        }
    return -1;
}
