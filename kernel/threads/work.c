#include "arch/threads.h"
#include "kernel/gheap.h"
#include "kernel/kprintf.h"
#include "kernel/mem.h"
#include "kernel/threads.h"
#include "lib/queue.h"
#include "lib/spinlock.h"
#include "util.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static GHEAP_CACHE(node_cache);
#define CREATION_RETRIES 3

static void __do_destroy(struct workqueue *queue) {
  // There should be no threads waiting so it is safe to force
  waitqueue_destroy(&queue->threads, true);
  queue->state = WORKQUEUE_DESTROYED;
}

static int check_thread(struct thread *thread, void *_) {
  // Just return 1 thread
  return 1;
}

static bool __handle_task(struct workqueue *queue) {
  spinlock_acquire(&queue->lock);
  if (queue->task_count == 0) {
    spinlock_release(&queue->lock);
    return false;
  }

  queue->task_count--;
  struct queue_node *node = queue_dequeue(&queue->queue);
  spinlock_release(&queue->lock);
  struct worknode *task =
      (struct worknode *)((uintptr_t)node - offsetof(struct worknode, node));
  void (*func)(void *) = task->func;
  void *param = task->param;
  gheap_cache_free(&node_cache, task);
  if (func) {
    func(param);
  } else {
    kprintf("Work queue encountered empty task!\n");
    panic();
  }

  return true;
}

static void __handle_death(struct workqueue *queue) {
  spinlock_acquire(&queue->lock);
  if (queue->state != WORKQUEUE_DESTROYING) {
#ifdef _DEBUG_
    if (queue->state == WORKQUEUE_DESTROYED) {
      kprintf("Workqueue encountered destroyed queue with running workers\n");
      panic();
    }
#endif

    spinlock_release(&queue->lock);
    return;
  }

  queue->thread_count--;
  if (queue->thread_count == 0)
    __do_destroy(queue);
  spinlock_release(&queue->lock);

  terminate(0);
}

static void __work_entry(void *workqueue) {
  struct workqueue *queue = workqueue;

  while (true) {
    if (!__handle_task(queue)) {
      waitqueue_wait(&queue->threads);
    }
    __handle_death(queue);
  }
}

// Assumes spinlock is already held
static void __create_worker(struct workqueue *queue) {
  queue->thread_count++;
  struct thread *thread = NULL;
  size_t retries = 0;
  do {
    if (retries >= CREATION_RETRIES) {
      queue->thread_count--;
      kprintf("Failed to create workqueue worker, current count: %u\n",
              queue->thread_count);
    }

    thread = create_thread(__work_entry, queue, queue->priority);
    retries++;
  } while (thread == NULL);
}

void workqueue_create(struct workqueue *queue, size_t jobs_per_thread,
                      int priority) {
  // After the first time, the cache will just return when trying to reinit it
  gheap_cache_create(&node_cache, sizeof(struct worknode), ZONE_ANY);

  queue->lock = (spinlock_t)SPINLOCK_ZERO(workqueue_lock);
  spinlock_acquire(&queue->lock);
  if (queue->state != WORKQUEUE_DESTROYED) {
    spinlock_release(&queue->lock);
    return;
  }

  QUEUE_INIT(&queue->queue);
  waitqueue_create(&queue->threads, check_thread);
  queue->jobs_per_thread = jobs_per_thread;
  queue->priority = priority;
  queue->state = WORKQUEUE_RUNNING;
  queue->task_count = 0;

  __create_worker(queue);
  spinlock_release(&queue->lock);
}

static void __wakeup_threads(struct workqueue *queue) {
  // Calculate needed threads
  size_t needed_threads =
      (queue->task_count + queue->jobs_per_thread - 1) / queue->jobs_per_thread;
  // Subtract the ones running
  needed_threads -= queue->thread_count - queue->threads.thread_count;

  // Attempt to wake a thread up
  while (needed_threads > 0) {
    if (queue->threads.thread_count == 0)
      break;
    waitqueue_awaken(&queue->threads, NULL);
    needed_threads--;
  }

  // Create threads
  while (needed_threads > 0) {
    __create_worker(queue);
    needed_threads--;
  }
}

int workqueue_work(struct workqueue *queue, void (*func)(void *), void *param) {
  spinlock_acquire(&queue->lock);
  if (queue->state == WORKQUEUE_CLEANING) {
    spinlock_release(&queue->lock);
    return 0;
  }

  struct worknode *task = gheap_cache_alloc(&node_cache);
  if (!task) {
    spinlock_release(&queue->lock);
    return 0;
  }

  task->func = func;
  task->param = param;
  // kprintf("%p\n", queue->queue.tail);
  // for (volatile long i = 0; i < 10000000000; i++);
  queue_enqueue(&queue->queue, &task->node);
  queue->task_count++;

  __wakeup_threads(queue);
  spinlock_release(&queue->lock);
  return 1;
}

// Force says whether it should be destroyed without finishing jobs
int workqueue_destroy(struct workqueue *queue, bool force) {
  spinlock_acquire(&queue->lock);
  if (queue->task_count == 0) {
    // Just destroy
    queue->state = WORKQUEUE_DESTROYING;
    spinlock_release(&queue->lock);
    return 1;
  } else if (force) {
    queue->state = WORKQUEUE_DESTROYING;
    // Free all tasks
    while (true) {
      struct queue_node *node = queue_dequeue(&queue->queue);
      if (!node)
        break;
      struct worknode *task =
          (struct worknode *)((uintptr_t)node -
                              offsetof(struct worknode, node));
      gheap_cache_free(&node_cache, task);
    }
    spinlock_release(&queue->lock);
    return 1;
  }
  spinlock_release(&queue->lock);

  return 0;
}
