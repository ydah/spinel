/* Build-time constant initialization: the constants marked `# spinel: bake`
   (docs/bake.md).

   The parser finds the marks (bake_scan.c). The driver builds and runs
   stage 0, a program that computes each marked constant and writes it with
   Marshal.dump, and keeps the bytes (bake.c). Codegen writes the bytes into
   the C and loads them where the constant's value was computed. */
#ifndef SPINEL_BAKE_H
#define SPINEL_BAKE_H

#include <stddef.h>

#include "ct_value.h"

typedef struct {
  char *path;            /* the file, absolute */
  char *shown;           /* the file as the node table names it */
  int line;              /* the line of the constant write */
  char *name;            /* the constant's full name: Kana::TABLE */
  unsigned char *data;   /* the Marshal bytes stage 0 wrote */
  size_t len;
  char *frozen;          /* the frozen? flags stage 0 wrote ("1" / "0" each) */
} BakeConst;

extern BakeConst *g_bake;
extern int g_nbake;
/* --bake-stage0: this compile is stage 0. Marks are plain comments, and the
   program refuses the values of the build machine (bake.c). */
extern int g_bake_stage0;
/* --bake-allow and --bake-input, each entry once */
extern char **g_bake_allow, **g_bake_inputs;
extern int g_bake_nallow, g_bake_ninputs;
extern int g_bake_verify;
/* --bake-mode: how codegen writes a baked value (docs/bake.md) */
enum { BAKE_AUTO, BAKE_MARSHAL, BAKE_STATIC };
extern int g_bake_mode;

/* (parser) record the marks of a parsed file of the program; 0 after an
   error it reported. parser and root are Prism's. */
int sp_bake_scan(const void *parser, const void *root, const char *path, const char *shown);

/* (driver) build and run stage 0 for the marks; 0 on success */
int bake_stage0(const char *argv0, const char *source, const char *int_overflow, const char *cc_cmd);

/* (driver) a program of stage 0 that reads ARGV or $0: reported, 1 */
int bake_stage0_refusals(const void *nt);
/* (driver) the C that stage 0 adds to its own program: the guards */
const char *bake_stage0_guards(void);
/* (codegen) the marked constant written at line `line` of file `shown`, or NULL */
const BakeConst *bake_find(const char *shown, int line);

/* (codegen) the value of Marshal bytes, with the frozen? flags of stage 0
   (bake.c's walk; NULL: none), into v (bake_marshal.c); 0 and a message in
   *err when the bytes hold what a baked value does not */
int bake_marshal_read(const unsigned char *p, size_t n, const char *frozen, Mv *v, char **err);
/* v as text: Ruby's inspect, with `#N=` on an object referenced again and
   `#N` at each later reference, and `.freeze` on a frozen object */
void bake_mv_print(Mv v, MvBuf *b);
/* --bake-read-marshal FILE [FLAGS]: print the value of FILE */
int bake_read_marshal_main(const char *path, const char *flags);

#endif
