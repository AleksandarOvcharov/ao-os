#ifndef SYSCALL_H
#define SYSCALL_H

#include <stdint.h>
#include "ao/calls.h"

int64_t syscall_dispatch(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3);

#endif
