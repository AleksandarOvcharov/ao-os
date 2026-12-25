#ifndef JOURNAL_FORMAT_H
#define JOURNAL_FORMAT_H

/* Private to kernel/fs/ext4/: Linux's journal (jbd2), whose numbers are big-endian. */

#define MAGIC 0xC03B3998u
enum { DESCRIPTOR = 1, COMMIT, OLD_SUPER, SUPER, REVOKE };                      /* kinds of blocks */
enum { J_KIND = 4, J_NUMBER = 8, J_BLOCK_SIZE = 12, J_LENGTH = 16, J_FIRST = 20, J_NEXT = 24, J_START = 28, J_INCOMPAT = 40, J_UUID = 48,
       J_SUM_KIND = 80, J_FAST_BLOCKS = 84, J_CHECKSUM = 252 };
enum { REVOKES = 1, WIDE_NUMBERS = 2, ASYNC = 4, SUMS2 = 8, SUMS3 = 16, FAST = 32 };    /* J_INCOMPAT */
enum { ESCAPED = 1, SAME_UUID = 2, LAST = 8 };                                  /* of a block listed in a descriptor */

#endif
