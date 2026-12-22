#ifndef AODE_H
#define AODE_H

/* AODE, the optional desktop (kernel/aode/): what the rest of the kernel may use. */
int  aode_start(void);      /* 0, or -1 without a graphics mode or enough memory */
int  aode_active(void);

#endif
