#ifndef _KERNEL_ABS_TIME_H_
#define _KERNEL_ABS_TIME_H_

#include <stdint.h>
#include <stdbool.h>

// The parameter prec specifies the precedence of this function. Lowest precedence wins. Range is 0-255
void abs_register(uint64_t (*abs_func)(void), uint64_t freq, int prec);

// Get abs time stamp
uint64_t abs_time(void);
// How many ticks are there in a millisecond
uint64_t abs_ms_ticks(void);
// How many ticks are there in a second (this is in place to ensure more precision)
uint64_t abs_sec_ticks(void);

#endif

