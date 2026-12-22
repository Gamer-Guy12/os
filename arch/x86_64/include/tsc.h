#ifndef _ARCH_x86_64_TSC_H_
#define _ARCH_x86_64_TSC_H_

#include <stdint.h>

void init_tsc(void);
uint64_t rdtsc(void);

#endif

