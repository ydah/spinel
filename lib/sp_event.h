/* Runtime event hooks (docs/internals/events.md).
   A runtime built with -DSP_EVENT_HOOKS (make event-hooks-archive) calls
   these functions at thread, synchronization and allocation events. The
   runtime defines each one weak and empty; a tool links an object that
   defines the ones it wants. A build without SP_EVENT_HOOKS compiles no
   call, so its code does not change.
   Pointers are opaque: a tool uses them as identities and does not read
   the objects. `data` points at a word the runtime keeps for the tool in
   each thread (NULL for the main thread and for a worker with no thread). */
#ifndef SP_EVENT_H
#define SP_EVENT_H
#include <stddef.h>
#ifdef SP_EVENT_HOOKS
/* Thread.new, in the creating thread, before the new one can run.
   file and line are the Thread.new site (NULL and 0 when not known). */
void sp_hook_thread_create(void *t, void **data, const char *file, long line);
/* This worker now runs thread t (NULL: the main thread or no thread). */
void sp_hook_thread_switch(void *t, void **data);
/* The first and the last thing thread t runs. */
void sp_hook_thread_begin(void *t);
void sp_hook_thread_end(void *t);
/* Thread#join or #value returned: t is dead. Also when t, dying, raises
   its exception in main (exit, abort_on_exception). */
void sp_hook_thread_join(void *t);
/* A Mutex was taken, or is about to be released. */
void sp_hook_mutex_lock(void *m);
void sp_hook_mutex_unlock(void *m);
/* A value went into, or came out of, a Queue or SizedQueue. */
void sp_hook_queue_push(void *q);
void sp_hook_queue_pop(void *q);
/* ConditionVariable#signal or #broadcast, and the return from #wait. */
void sp_hook_cond_signal(void *cv);
void sp_hook_cond_wait(void *cv);
/* n bytes at p are new: a collected object (from any allocator, a
   recycled pool slot too), or a container payload from the slab. */
void sp_hook_alloc(void *p, size_t n);
/* A Signal.trap proc begins, or has ended, on the thread that runs it. */
void sp_hook_trap_enter(void);
void sp_hook_trap_leave(void);
/* A #raise, a #kill or an exception another thread passes on (exit,
   abort_on_exception) was queued for fiber f, or f took one. */
void sp_hook_interrupt_send(void *f);
void sp_hook_interrupt_take(void *f);
/* Bytes are about to be written to descriptor fd, or were read from it. A
   pipe, a socket or a file then orders the writer before the reader. */
void sp_hook_io_write(int fd);
void sp_hook_io_read(int fd);
/* A fault handler leaves by a raise (a stack overflow): it does not
   return, so a tool that tracks the handler's entry resets it here. */
void sp_hook_signal_escape(void);
/* Descriptors a and b are the two ends of one pipe or socket pair. */
void sp_hook_io_pair(int a, int b);
#define SP_HOOK(call) (call)
#define SP_HOOKS_ON 1
#else
#define SP_HOOK(call) ((void)0)
#define SP_HOOKS_ON 0
#endif
#endif
