#ifndef PARTITION_H
#define PARTITION_H

#include <stdint.h>

#define PARTITION_NONE 0            /* the whole disk is one volume */
#define PARTITION_GPT  0xEE         /* a table that does not say more than "data" */

/* Offers the volumes of a disk to mount() until it takes one: the whole disk, then what is in its MBR (kind is the
 * type there), then in its GPT. 0, or -1 if it took none. */
int partition_find(uint32_t disk, int (*mount)(uint32_t disk, uint32_t start, int kind));

#endif
