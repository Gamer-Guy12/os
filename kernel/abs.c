#include "kernel/abs_time.h"
#include "kernel/kprintf.h"
#include "lib/spinlock.h"
#include "util.h"
#include <stdint.h>

#define ROUND_UP(num, to) ((((num) + (to) - 1) / (to)) * (to))
#define ROUND_DOWN(num, to) (((num) / (to)) * (to))

static SPINLOCK(abs_lock);
static uint64_t (*abs)(void) = NULL;
static int cur_prec = 255;
static uint64_t cur_freq = 0;
// Current frequency / 1000
static uint64_t cur_ms_freq = 0;

// The parameter prec specifies the precedence of this function. Lowest precedence wins. Range is 0-255
void abs_register(uint64_t (*abs_func)(void), uint64_t freq, int prec) {
  if (prec < 0 || prec > 255) {
    kprintf("Absolute time function precedence out of range: %d\n", prec);
    panic();
  }

  spinlock_acquire(&abs_lock);

  if (prec > cur_prec) {
    spinlock_release(&abs_lock);
    return;
  }

  if (prec == cur_prec && freq < cur_freq) {
    spinlock_release(&abs_lock);
    return;
  }

  cur_freq = freq;
  abs = abs_func;
  uint64_t up_freq = ROUND_UP(cur_freq, 1000);
  uint64_t down_freq = ROUND_DOWN(cur_freq, 1000);

  if (freq - down_freq < 500) cur_ms_freq = down_freq / 1000;
  else cur_ms_freq = up_freq / 1000;
  spinlock_release(&abs_lock);
}

// Get abs time stamp
uint64_t abs_time(void) {
  if (!abs) {
    kprintf("Tried to use abs_time function while not initialized\n");
  }
  return abs();
}

// How many ticks are there in a millisecond
uint64_t abs_ms_ticks(void) {
  return cur_ms_freq;
}

// How many ticks are there in a second (this is in place to ensure more precision)
uint64_t abs_sec_ticks(void) {
  return cur_freq;
}


