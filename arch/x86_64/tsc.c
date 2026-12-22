#include "tsc.h"
#include "apic.h"
#include "asm.h"
#include "kernel/cores.h"
#include "kernel/kprintf.h"
#include "lib/spinlock.h"
#include "util.h"
#include <stdint.h>

// This is the same across all cores if the TSC is being used so it is fine to have one global variable
static uint64_t tsc_freq = 0;
static SPINLOCK(tsc_config);
static bool configuring = false;
static bool configured = false;
static uint64_t start_tsc = 0;

// How long the TSC should wait (in ms) to calibrate itself
#define CONFIGURE_LENGTH 10

uint64_t rdtsc(void) {
  uint64_t low = 0;
  uint64_t high = 0;
  __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
  return (high << 32) | low;
}

static void timer_handler(void *_) {
  uint64_t end_tsc = rdtsc();
  uint64_t gap = end_tsc - start_tsc;
  tsc_freq = gap * 1000 / CONFIGURE_LENGTH;
  kprintf("%u %u tsc\n", tsc_freq, get_core_id());

  configured = true;
  configuring = false;
}

void init_tsc(void) {
  spinlock_acquire(&tsc_config);
  while (configuring) {}

  if (configured) {
    spinlock_release(&tsc_config);
    return;
  }

  uint32_t a, b, c, d = 0;
  // This gets the processor capabilities
  cpuid(0x80000007, &a, &d);

  if (!(d & 1 << 8)) {
    kprintf("[INIT] TSC is not invariant on core\n");
    configured = true;
    spinlock_release(&tsc_config);
    return;
  }

  // This gets the TSC frequency 
  cpuid_all(0x15, &a, &b, &c, &d);

  if (b == 0 || c == 0) {
    kprintf("[INIT] TSC frequency not found on leaf cpuid 0x15 on core\n");
  } else {
    tsc_freq = c * b / a;
    configured = true;
    spinlock_release(&tsc_config);
    return;
  }

  // Use this APIC to get the TSC frequency (it has been enabled by now but hasn't started being used)
  start_tsc = rdtsc();
  if (!apic_set_ms(timer_handler, NULL, CONFIGURE_LENGTH)) {
    kprintf("[INIT] Failed to configure the TSC\n");
    spinlock_release(&tsc_config);
    return;
  }

  configuring = true;

  // Waits for the handler to come in
  spinlock_release(&tsc_config);

  while (!configured) {}
}
INITFUNC(init_tsc, CALL_CLS_LATE);
