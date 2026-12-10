/* A tracer over the runtime event hooks (lib/sp_event.h).
   Link it into a program built with the hooks archive:

     spinel app.rb -c -o app.c
     cc -DSP_THREADS -DSP_EVENT_HOOKS -Ilib ... app.c tools/event_trace.c \
        lib/libspinel_rt_mt_ev.a -lm -lpthread

   SPINEL_EVENT_TRACE=FILE writes each event, in the order they happen,
   with the time in microseconds and the thread: T0 is the main thread.
   SPINEL_EVENT_SUMMARY=FILE writes, at exit, how many of each event there
   were and where the threads were created. The summary leaves out thread
   switches and allocations, whose number depends on the scheduling. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { EV_CREATE, EV_BEGIN, EV_END, EV_JOIN, EV_LOCK, EV_UNLOCK, EV_PUSH, EV_POP,
       EV_SIGNAL, EV_WAIT, EV_SWITCH, EV_ALLOC, EV_N };
static const char *const ev_name[EV_N] = {
  "thread_create", "thread_begin", "thread_end", "thread_join", "mutex_lock",
  "mutex_unlock", "queue_push", "queue_pop", "cond_signal", "cond_wait",
  "thread_switch", "alloc" };

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static FILE *trace;
static long counts[EV_N];
static long nthreads;
/* the creation sites, in creation order */
static char **sites;
static long nsites, capsites;
static __thread long cur_id;   /* the thread this worker runs: 0 is main */
static double t0;

static double now_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1e3;
}

static int cmp_str(const void *a, const void *b) {
  return strcmp(*(char *const *)a, *(char *const *)b);
}

static void summary(void) {
  const char *path = getenv("SPINEL_EVENT_SUMMARY");
  if (!path) return;
  FILE *f = fopen(path, "w");
  if (!f) return;
  for (int k = 0; k < EV_N; k++)
    if (k != EV_SWITCH && k != EV_ALLOC) fprintf(f, "%s %ld\n", ev_name[k], counts[k]);
  qsort(sites, (size_t)nsites, sizeof *sites, cmp_str);
  for (long i = 0; i < nsites; i++) fprintf(f, "created at %s\n", sites[i]);
  fclose(f);
}

static void init(void) {
  static int done;
  if (done) return;
  done = 1;
  t0 = now_us();
  const char *path = getenv("SPINEL_EVENT_TRACE");
  if (path) trace = fopen(path, "w");
  atexit(summary);
}

static void note(int k, long id, const void *obj, const char *extra) {
  pthread_mutex_lock(&mu);
  init();
  counts[k]++;
  if (trace) {
    fprintf(trace, "%10.0f T%ld %s", now_us() - t0, id, ev_name[k]);
    if (obj) fprintf(trace, " %p", obj);
    if (extra) fprintf(trace, " %s", extra);
    fputc('\n', trace);
  }
  pthread_mutex_unlock(&mu);
}

void sp_hook_thread_create(void *t, void **data, const char *file, long line) {
  char buf[512];
  snprintf(buf, sizeof buf, "%s:%ld", file ? file : "(internal)", line);
  pthread_mutex_lock(&mu);
  init();
  long id = ++nthreads;
  *data = (void *)(intptr_t)id;
  if (nsites == capsites) {
    capsites = capsites ? capsites * 2 : 16;
    sites = realloc(sites, sizeof *sites * (size_t)capsites);
  }
  sites[nsites++] = strdup(buf);
  pthread_mutex_unlock(&mu);
  char extra[560];
  snprintf(extra, sizeof extra, "T%ld at %s", id, buf);
  note(EV_CREATE, cur_id, t, extra);
}
void sp_hook_thread_switch(void *t, void **data) {
  (void)t;
  cur_id = data ? (long)(intptr_t)*data : 0;
  note(EV_SWITCH, cur_id, NULL, NULL);
}
void sp_hook_thread_begin(void *t) { note(EV_BEGIN, cur_id, t, NULL); }
void sp_hook_thread_end(void *t) { note(EV_END, cur_id, t, NULL); }
void sp_hook_thread_join(void *t) { note(EV_JOIN, cur_id, t, NULL); }
void sp_hook_mutex_lock(void *m) { note(EV_LOCK, cur_id, m, NULL); }
void sp_hook_mutex_unlock(void *m) { note(EV_UNLOCK, cur_id, m, NULL); }
void sp_hook_queue_push(void *q) { note(EV_PUSH, cur_id, q, NULL); }
void sp_hook_queue_pop(void *q) { note(EV_POP, cur_id, q, NULL); }
void sp_hook_cond_signal(void *cv) { note(EV_SIGNAL, cur_id, cv, NULL); }
void sp_hook_cond_wait(void *cv) { note(EV_WAIT, cur_id, cv, NULL); }
void sp_hook_alloc(void *p, size_t n) {
  (void)p; (void)n;
  /* counted only: one line per allocation would swamp the trace */
  __atomic_fetch_add(&counts[EV_ALLOC], 1, __ATOMIC_RELAXED);
}
