/* A demo of --instrument=access (lib/sp_access.h): counts the reads and
   writes of each site and prints them at exit, one line per site that ran:
   "file:line reads N writes M". tools/access_count_test.sh links it. */
#include <stdio.h>
#include <stdlib.h>
#include "sp_access.h"

static long *g_reads, *g_writes;

static void count_init(void) {
  if (g_reads) return;
  g_reads = calloc((size_t)sp_acc_nsites + 1, sizeof *g_reads);
  g_writes = calloc((size_t)sp_acc_nsites + 1, sizeof *g_writes);
  if (!g_reads || !g_writes) abort();
}

/* The counts are not atomic: the demo runs one worker (SPINEL_WORKERS=1). */
void sp_acc_read(const void *addr, int site) {
  (void)addr;
  count_init();
  g_reads[site]++;
}
void sp_acc_write(const void *addr, int site) {
  (void)addr;
  count_init();
  g_writes[site]++;
}

__attribute__((destructor)) static void count_report(void) {
  if (!g_reads) return;
  for (int i = 0; i < sp_acc_nsites; i++)
    if (g_reads[i] || g_writes[i])
      fprintf(stderr, "%s reads %ld writes %ld\n", sp_acc_sites[i], g_reads[i], g_writes[i]);
}
