/* kernel/drivers/storage/gpt.c on a disk of 40 MB in memory. With a name it writes the disk there, for other tools to look at. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "disk.h"
#include "gpt.h"

#define SECTORS 81920u
#define CHECK(e) do { if (!(e)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #e); exit(1); } } while (0)

static uint8_t disk[SECTORS][512], before[SECTORS][512];
static const uint8_t id[16] = { 1, 2, 3 }, id2[16] = { 4, 5, 6 };

uint32_t disk_get_sector_count(void) { return SECTORS; }
int disk_read_sector(uint32_t lba, uint8_t* b) { if (lba >= SECTORS) return -1; memcpy(b, disk[lba], 512); return 0; }
int disk_write_sector(uint32_t lba, const uint8_t* b) { if (lba >= SECTORS) return -1; memcpy(disk[lba], b, 512); return 0; }

int main(int argc, char** argv) {
    uint32_t start, n;
    CHECK(gpt_open() == 0);
    gpt_new(id);
    CHECK(gpt_free(&start) == SECTORS - 4096 && start == 2048);
    CHECK(gpt_add(2048, 20480, id) == 0);
    CHECK(gpt_open() == 0);                                 /* nothing says yet that there is a table */
    gpt_protect(disk[0]);
    CHECK(gpt_open() == 128 && gpt_partition(0, &start, &n) == 0 && start == 2048 && n == 20480 && gpt_is_efi(0) && gpt_partition(1, &start, &n) == -1);

    CHECK(gpt_free(&start) == SECTORS - 2048 - 22528 && start == 22528);
    CHECK(gpt_add(20480, 4096, id2) == -1 && gpt_add(22528, SECTORS - 22528, id2) == -1 && gpt_add(1, 10, id2) == -1);     /* others', the copy's, the table's */
    CHECK(gpt_open() && gpt_add(61440, 2048, id2) == 0);
    CHECK(gpt_open() && gpt_free(&start) == 61440 - 22528 && start == 22528);        /* between the two */
    CHECK(gpt_partition(0, &start, &n) == 0 && start == 2048 && n == 20480 && gpt_partition(1, &start, &n) == 0 && start == 61440);

    memcpy(before, disk, sizeof disk);
    for (int part = 0; part < 2; part++) {                  /* the first header, then the first table: the copy is as good, but only to read */
        disk[part ? 2 : 1][40] ^= 1;
        CHECK(gpt_open() == 128 && gpt_partition(1, &start, &n) == 0 && start == 61440 && n == 2048);
        CHECK(gpt_free(&start) == 0 && gpt_add(22528, 2048, id2) == -1);
        disk[part ? 2 : 1][40] ^= 1;
        CHECK(memcmp(before, disk, sizeof disk) == 0);
    }
    disk[1][40] ^= 1; disk[SECTORS - 1][40] ^= 1;
    CHECK(gpt_open() == 0);
    memcpy(disk, before, sizeof disk);
    if (argc > 1) { FILE* f = fopen(argv[1], "wb"); CHECK(f && fwrite(disk, sizeof disk, 1, f) == 1 && fclose(f) == 0); }

    for (int i = 0; i < 5000; i++) {                       /* any damage is refused or harmless */
        disk[1 + rand() % 3][rand() % 512] ^= (uint8_t)(1 << rand() % 8);
        int found = gpt_open();
        CHECK(found == 128 && gpt_partition(0, &start, &n) == 0 && start == 2048);
        memcpy(disk[1], before[1], 3 * 512);
    }
    printf("PASS GPT\n");
    return 0;
}
