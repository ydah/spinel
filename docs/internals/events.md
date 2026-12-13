# Runtime event hooks

A runtime built with `-DSP_EVENT_HOOKS` (`make event-hooks-archive`, which
writes `lib/libspinel_rt_mt_ev.a`) calls a function at each thread,
synchronization and allocation event. `lib/sp_event.h` declares the
functions. The runtime defines each one weak and empty, so a tool links an
object that defines only the ones it wants. A build without
`SP_EVENT_HOOKS` compiles no call: its runtime and its generated C do not
change.

A program uses the hooks when its C is compiled with `-DSP_EVENT_HOOKS` and
linked with the hooks archive in place of `libspinel_rt_mt.a`. The define
matters for the C too: it adds a word to `sp_thread` that the hooks own.

The demo is a tracer, `tools/event_trace.c`. `make event-hooks-test` builds
`test/event_hooks/*.rb` with it and compares the output and the tracer's
summary with `test.rb.expected`. `tools/event_trace_test.sh --corpus` runs
the threaded tests of `test/` with it.

```sh
make event-hooks-archive
SPINEL_EVENT_TRACE=/dev/stderr ./app   # app built as tools/event_trace_test.sh does
```

## Events

| Hook | Called from | When |
|---|---|---|
| `sp_hook_thread_create(t, data, file, line)` | `thread_spawn` | `Thread.new`, in the creating thread, before the new thread is on a run queue. `file` and `line` are the `Thread.new` site |
| `sp_hook_thread_switch(t, data)` | `run_thread_once` | A worker starts or stops running thread `t`. `t` is the thread that runs from now on: the main thread, or `NULL` on a helper worker with no thread |
| `sp_hook_thread_begin(t)` | `run_thread_once` | Before the first instruction of `t` |
| `sp_hook_thread_end(t)` | `run_thread_once` | After the last instruction of `t`, before the worker switches away |
| `sp_hook_thread_join(t)` | `sp_Thread_join`, `sp_Thread_join_timeout`, `sp_Thread_value`; `run_thread_once` | The wait returned and `t` is dead; or `t` is dying with an exception it raises in main (`exit`, `abort_on_exception`) |
| `sp_hook_mutex_lock(m)` | `sp_Mutex_lock` (and so `sp_mutex_relock`), `sp_Mutex_try_lock`; `sp_fin_run_pending` with the finalizer lock | After the Mutex is taken; after the thread becomes the one running finalizers |
| `sp_hook_mutex_unlock(m)` | `sp_Mutex_unlock`, `sp_sched_block_wl`, `sp_sched_block_timeout`, the two ConditionVariable timeout paths, `sp_mutex_release_held`; `sp_fin_register`, `sp_fin_run_pending` with the finalizer lock | Before the Mutex is released; after a finalizer is registered, before the finalizer runner is given up |
| `sp_hook_queue_push(q)` | `sp_queue_push_impl` | After the value is in the buffer, under the queue's lock |
| `sp_hook_queue_pop(q)` | `sp_queue_take` | Before the value is taken, under the queue's lock |
| `sp_hook_cond_signal(cv)` | `sp_CondVar_signal`, `sp_CondVar_broadcast` | Before the waiters are woken |
| `sp_hook_cond_wait(cv)` | `sp_CondVar_wait`, `sp_CondVar_wait_timeout`, `sp_CondVar_wait_nb` | The wait returned, with the Mutex held again |
| `sp_hook_alloc(p, n)` | `sp_gc_alloc_full`, `sp_slab_alloc`, `sp_slab_alloc_raw`, `sp_slab_zalloc_raw`, the pool pops (`SP_POOL_NEW`, the PolyArray pool) | The memory at p is new: an object, or a payload such as an Array's elements. The hooks build turns the lean allocation fronts off, so every object comes through here |
| `sp_hook_trap_enter()`, `sp_hook_trap_leave()` | `sp_sched_trap_enter`, `sp_sched_trap_leave` (`sp_trap_call`) | A `Signal.trap` proc begins and ends, on the thread that runs it (the trap thread, or main before the first thread). CRuby runs it on the main thread, between two of its steps |
| `sp_hook_interrupt_send(f)`, `sp_hook_interrupt_take(f)` | `sp_fiber_inject_publish`, `sp_fiber_set_raise_inject_behind_exit`; `sp_fiber_consume_inject`, `sp_fiber_fire_inject_at` | A `#raise`, a `#kill`, or an exception passed on to main (`exit`, `abort_on_exception`) is queued for fiber f, and f takes it |
| `sp_hook_io_write(fd)`, `sp_hook_io_read(fd)` | The `write(2)`, `read(2)`, `send(2)`, `sendto(2)`, `recv(2)` and `recvfrom(2)` calls of `lib/sp_io.c` and `lib/sp_net.c` | Bytes go into descriptor fd, or came out of it. Data through a pipe, a socket or a file orders the writer before the reader |
| `sp_hook_io_pair(a, b)` | `sp_io_make_pipe`, `sp_net_socketpair` | a and b are the two ends of one pipe or socket pair |
| `sp_hook_signal_escape()` | `sp_fiber_fault_handler` | The fault handler leaves by a raise (a stack overflow) instead of returning |

The Mutex events cover `Monitor` too: `builtins/monitor.rb` is written over
`Mutex`. A thread that dies holding a Mutex releases it in
`sp_mutex_release_held`, after the worker switched away from the thread, so
that unlock is reported in the worker's context, not the dead thread's.

## Where a thread waits

Every function in `lib/sp_sched.c` that parks the running thread, and the
event that orders it with the thread that wakes it.

| Function | Ruby | Event |
|---|---|---|
| `sp_thread_await`, `sp_Thread_join_timeout` | `Thread#join`, `#value` | `thread_end`, `thread_join` |
| `sp_mutex_lock_thread` | `Mutex#lock` | `mutex_unlock`, `mutex_lock` |
| `sp_CondVar_wait_impl`, `sp_CondVar_wait_timeout_impl` | `ConditionVariable#wait` | `cond_signal`, `cond_wait`, and the Mutex events |
| `sp_queue_push_impl` | `SizedQueue#push` on a full queue | `queue_pop`, `queue_push` |
| `sp_Queue_pop`, `sp_Queue_pop_timeout` | `Queue#pop` | `queue_push`, `queue_pop` |
| `sp_sched_sleep`, `sp_Thread_stop`, `sp_Mutex_sleep` | `sleep`, `Thread.stop`, `Mutex#sleep` | none: a wake-up (`Thread#wakeup`, `#run`) does not order memory in Ruby. `Mutex#sleep` has the Mutex events |
| `sp_sched_wait_io`, `sp_sched_wait_io_timeout` | I/O waits | none: the I/O itself is outside the program |
| `sp_sched_wait_child_flags` | `Process.wait` | none |
| `sp_offload_call` | `ffi_func ..., offload: true` | none: the C code is outside the program |
| `sp_sched_threads_started` | the first `Thread.new` starting the workers | none |
