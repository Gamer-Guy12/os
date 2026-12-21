#include "interrupts.h"
#include "kernel/kprintf.h"
#include "kernel/threads.h"
#include <stdbool.h>

void terminate(int code) {
  struct thread *thread = get_cur_thread();
  thread->exit_code = code;
  thread->state = THREAD_TERMINATED;
  while (true)
    schedule();
}

static void int_check(void) {
  if (check_interrupts())
    kprintf("Failure\n");
}

void schedule(void) {
  disable_interrupts();
  struct thread *cur = get_cur_thread();

retry:;
  struct thread *next = pop_thread();
  do_preemption();
  if (next != cur && next != NULL) {
    switch_threads(next);
  }

  if (cur->state != THREAD_RUNNING)
    goto retry;
  int_check();
  enable_interrupts();
}

void preempt(void) { schedule(); }
