#ifndef GPT_H
#define GPT_H

#include <stdint.h>

/* The partition table of newer disks (kernel/drivers/storage/gpt.c). All of it is about the disk that is selected,
 * and works on one table in memory: open or make one first. */
int gpt_open(void);                             /* how many entries it has; 0: no table, or both copies are damaged */
int gpt_partition(int i, uint32_t* start, uint32_t* sectors);  /* 0, or -1: entry i is empty or above 2 TB */
int gpt_is_efi(int i);                          /* the firmware's own partition, and AO OS's */
uint32_t gpt_free(uint32_t* start);             /* the largest piece that belongs to nobody, in sectors; 0 if the first table is damaged */

void gpt_new(const uint8_t id[16]);             /* an empty table for the whole disk; gpt_add() writes it. The numbers are random */
int gpt_add(uint32_t start, uint32_t sectors, const uint8_t id[16]);   /* a partition for AO OS. 0 or -1 */
void gpt_protect(uint8_t* boot_sector);         /* says to what does not know GPT that the disk is full */

#endif
