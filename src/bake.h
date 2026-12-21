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
  int vread;             /* bake_value: 0 not read yet, 1 read, -1 failed */
  Mv v;                  /* ...the value read */
  char *verr;            /* ...or why it failed */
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

/* (driver) build and run stage 0 for the marks, under the guard of lib_dir
   (spinel_bake_guard.c); 0 on success */
int bake_stage0(const char *argv0, const char *lib_dir, const char *source, const char *int_overflow, const char *cc_cmd);

/* (driver) a program of stage 0 that reads ARGV or $0: reported, 1 */
int bake_stage0_refusals(const void *nt);
/* --bake-mark=PATH:LINE (stage 0): the marked constants, in the order of
   the build that runs stage 0; the guard (lib/spinel_bake_guard.c) is told
   which one is being computed */
extern char **g_bake_marks;
extern int g_bake_nmarks;
/* (codegen) the number of the marked constant written at line `line` of
   file `shown` in stage 0, or -1 */
int bake_stage0_mark(const char *shown, int line);
/* (codegen) the marked constant written at line `line` of file `shown`, or NULL */
const BakeConst *bake_find(const char *shown, int line);
/* the value of bc, read once (bake_marshal_read); 0 and the reason in *err
   when the bytes hold what a baked value does not */
int bake_value(const BakeConst *bc, Mv *v, const char **err);

/* `spinel bake --suggest` (A11): each constant write of the program's
   files, and the first line of its file that is not a definition (0: none) */
typedef struct { char *shown; int line; char *name; int nondef; } BakeSgConst;
extern BakeSgConst *g_bake_sg;
extern int g_nbake_sg;
/* --bake-suggest-build=PATH: this compile times each constant write and
   writes the list of g_bake_sg to PATH (bake.c) */
extern const char *g_bake_suggest;
/* (codegen) the index in g_bake_sg of the constant written at line `line`
   of file `shown`, or -1 */
int bake_suggest_index(const char *shown, int line);
/* (driver) write the list; the C the program adds: the timers and the
   guards, which note what stage 0 would refuse and go on */
int bake_suggest_write_list(void);
const char *bake_suggest_runtime(void);
/* `spinel bake --suggest FILE [OPTIONS] [-- ARGS]` */
int bake_suggest_main(int argc, char **argv);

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
