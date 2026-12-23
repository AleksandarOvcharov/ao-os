/* Stands in for ao.h, which only compiles for AO OS, in the browser's host test. */
#define AO_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp1251.h"

#define ao_strlen strlen
#define ao_strcpy strcpy
#define ao_strcmp strcmp
#define ao_memset memset
#define ao_memcpy memcpy
#define ao_itoa(n, s) sprintf(s, "%d", n)
