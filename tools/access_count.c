/* A demo of --instrument=access (lib/sp_access.h): counts the reads and
   writes of each site and prints them at exit, one line per site that ran:
   "file:line reads N writes M", then where objects became shared:
   "shared N at WHERE". tools/access_count_test.sh links it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static struct { char *where; long n; } g_share[256];
static int g_nshare;
void sp_acc_share_hook(const char *where, long n) {
  int i = 0;
  while (i < g_nshare && strcmp(g_share[i].where, where)) i++;
  if (i == g_nshare) {
    if (g_nshare == 256) return;
    g_share[g_nshare++].where = strdup(where);
  }
  g_share[i].n += n;
}

__attribute__((destructor)) static void count_report(void) {
  for (int i = 0; i < g_nshare; i++) fprintf(stderr, "shared %ld at %s\n", g_share[i].n, g_share[i].where);
  if (!g_reads) return;
  for (int i = 0; i < sp_acc_nsites; i++)
    if (g_reads[i] || g_writes[i])
      fprintf(stderr, "%s reads %ld writes %ld\n", sp_acc_sites[i], g_reads[i], g_writes[i]);
}
