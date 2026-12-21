/* The marks of build-time constant initialization, read from Prism's tree
   (bake.h, docs/bake.md). A mark is the comment `# spinel: bake` on the line
   before a constant write. A file with a mark holds definitions only, so
   that stage 0 runs nothing else when it loads the file. */
#include "prism.h"
#include "bake.h"
#include "node_table.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

BakeConst *g_bake;
int g_nbake;
static int g_capbake;
int g_bake_stage0;
char **g_bake_allow, **g_bake_inputs;
int g_bake_nallow, g_bake_ninputs;
int g_bake_verify;
char **g_bake_marks;
int g_bake_nmarks;
int g_bake_mode;
BakeSgConst *g_bake_sg;
int g_nbake_sg;
static int g_capbake_sg;
const char *g_bake_suggest;

static int bk_line(const pm_parser_t *p, const uint8_t *at) {
  return (int)pm_newline_list_line_column(&p->newline_list, at, p->start_line).line;
}

/* Is the comment [s, e) `# spinel: bake`? */
static int bk_is_mark(const uint8_t *s, const uint8_t *e) {
  static const char word[] = "spinel:";
  if (s < e && *s == '#') s++;
  while (s < e && *s == ' ') s++;
  if ((size_t)(e - s) < sizeof word - 1 || memcmp(s, word, sizeof word - 1) != 0) return 0;
  s += sizeof word - 1;
  while (s < e && *s == ' ') s++;
  if (e - s < 4 || memcmp(s, "bake", 4) != 0) return 0;
  s += 4;
  while (s < e && isspace(*s)) s++;
  return s == e;
}

static void bk_append(char *buf, size_t cap, const uint8_t *s, size_t n) {
  size_t l = strlen(buf);
  if (l + n + 3 >= cap) return;
  if (l) { memcpy(buf + l, "::", 2); l += 2; }
  memcpy(buf + l, s, n);
  buf[l + n] = '\0';
}

static void bk_const_name(const pm_parser_t *p, pm_constant_id_t id, char *buf, size_t cap) {
  const pm_constant_t *k = pm_constant_pool_id_to_constant(&p->constant_pool, id);
  bk_append(buf, cap, k->start, k->length);
}

/* The name a module's or class's constant path spells, appended */
static void bk_path_name(const pm_parser_t *p, const pm_node_t *n, char *buf, size_t cap) {
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_READ_NODE)) bk_const_name(p, ((const pm_constant_read_node_t *)n)->name, buf, cap);
  else if (PM_NODE_TYPE_P(n, PM_CONSTANT_PATH_NODE)) {
    const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)n;
    if (cp->parent) bk_path_name(p, cp->parent, buf, cap);
    bk_const_name(p, cp->name, buf, cap);
  }
}

static const pm_node_list_t *bk_stmts(const pm_node_t *n) {
  if (!n) return NULL;
  if (PM_NODE_TYPE_P(n, PM_STATEMENTS_NODE)) return &((const pm_statements_node_t *)n)->body;
  return NULL;
}

/* The calls a file of definitions makes at its top level */
static int bk_def_call(const pm_parser_t *p, const pm_call_node_t *c) {
  static const char *const ok[] = {
    "require", "require_relative", "attr_reader", "attr_writer", "attr_accessor", "include",
    "extend", "prepend", "private", "public", "protected", "module_function",
    "private_constant", "public_constant", NULL };
  if (c->receiver) return 0;
  const pm_constant_t *k = pm_constant_pool_id_to_constant(&p->constant_pool, c->name);
  for (int i = 0; ok[i]; i++)
    if (strlen(ok[i]) == k->length && memcmp(ok[i], k->start, k->length) == 0) return 1;
  return 0;
}

/* The first statement of list that is not a definition, or NULL; the
   bodies of classes and modules are looked into. With want_line > 0, also
   the constant write at that line: its full name into name. */
static const pm_node_t *bk_walk(const pm_parser_t *p, const pm_node_list_t *list, const char *nest,
                                int want_line, char *name, size_t cap, int *found) {
  const pm_node_t *bad = NULL;
  for (size_t i = 0; list && i < list->size; i++) {
    const pm_node_t *s = list->nodes[i];
    switch (PM_NODE_TYPE(s)) {
    case PM_MODULE_NODE: case PM_CLASS_NODE: {
      char inner[1024];
      snprintf(inner, sizeof inner, "%s", nest);
      const pm_node_t *path = PM_NODE_TYPE_P(s, PM_MODULE_NODE) ? ((const pm_module_node_t *)s)->constant_path
                                                                : ((const pm_class_node_t *)s)->constant_path;
      const pm_node_t *body = PM_NODE_TYPE_P(s, PM_MODULE_NODE) ? ((const pm_module_node_t *)s)->body
                                                                : ((const pm_class_node_t *)s)->body;
      bk_path_name(p, path, inner, sizeof inner);
      const pm_node_t *b = bk_walk(p, bk_stmts(body), inner, want_line, name, cap, found);
      if (!bad) bad = b;
      if (body && !bk_stmts(body) && !bad) bad = body;
      break;
    }
    case PM_SINGLETON_CLASS_NODE: {
      const pm_node_t *body = ((const pm_singleton_class_node_t *)s)->body;
      const pm_node_t *b = bk_walk(p, bk_stmts(body), nest, want_line < 0 ? want_line : 0, name, cap, found);
      if (!bad) bad = b;
      break;
    }
    case PM_CONSTANT_WRITE_NODE:
      if (want_line < 0) {   /* (suggest: every one) */
        char full[1024];
        snprintf(full, sizeof full, "%s", nest);
        bk_const_name(p, ((const pm_constant_write_node_t *)s)->name, full, sizeof full);
        if (g_nbake_sg == g_capbake_sg) {
          g_capbake_sg = g_capbake_sg ? g_capbake_sg * 2 : 16;
          g_bake_sg = realloc(g_bake_sg, (size_t)g_capbake_sg * sizeof *g_bake_sg);
          if (!g_bake_sg) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
        }
        g_bake_sg[g_nbake_sg++] = (BakeSgConst){ NULL, bk_line(p, s->location.start), strdup(full), 0 };
      }
      if (want_line > 0 && bk_line(p, s->location.start) == want_line) {
        snprintf(name, cap, "%s", nest);
        bk_const_name(p, ((const pm_constant_write_node_t *)s)->name, name, cap);
        *found = 1;
      }
      break;
    case PM_DEF_NODE: case PM_ALIAS_METHOD_NODE: case PM_CONSTANT_PATH_WRITE_NODE:
      break;
    case PM_CALL_NODE:
      if (!bk_def_call(p, (const pm_call_node_t *)s) && !bad) bad = s;
      break;
    default:
      if (!bad) bad = s;
      break;
    }
  }
  return bad;
}

int sp_bake_scan(const void *parser, const void *root, const char *path, const char *shown) {
  const pm_parser_t *p = parser;
  if (g_bake_stage0 || !root) return 1;
  if (g_bake_suggest) {
    const pm_node_list_t *top = bk_stmts((const pm_node_t *)((const pm_program_node_t *)root)->statements);
    int from = g_nbake_sg, found = 0;
    const pm_node_t *bad = bk_walk(p, top, "", -1, NULL, 0, &found);
    for (int k = from; k < g_nbake_sg; k++) {
      g_bake_sg[k].shown = strdup(shown);
      g_bake_sg[k].nondef = bad ? bk_line(p, bad->location.start) : 0;
    }
    return 1;   /* (the marks are comments here) */
  }
  int checked = 0;
  for (const pm_comment_t *c = (const pm_comment_t *)p->comment_list.head; c;
       c = (const pm_comment_t *)c->node.next) {
    if (c->type != PM_COMMENT_INLINE || !bk_is_mark(c->location.start, c->location.end)) continue;
    int line = bk_line(p, c->location.start) + 1;
    const pm_node_list_t *top = bk_stmts((const pm_node_t *)((const pm_program_node_t *)root)->statements);
    char name[1024] = "";
    int found = 0;
    const pm_node_t *bad = bk_walk(p, top, "", line, name, sizeof name, &found);
    if (!found) {
      fprintf(stderr, "spinel: %s:%d: `# spinel: bake` must come right before the write of a constant "
                      "(`NAME = value`)\n", shown, line);
      sp_parse_reported = 1;
      return 0;
    }
    if (bad && !checked) {
      fprintf(stderr, "spinel: %s:%d: not a definition: a file with a `# spinel: bake` constant holds "
                      "definitions only; move the constant to such a file\n", shown, bk_line(p, bad->location.start));
      sp_parse_reported = 1;
      return 0;
    }
    checked = 1;
    int dup = 0;
    for (int k = 0; k < g_nbake; k++)
      if (g_bake[k].line == line && strcmp(g_bake[k].path, path) == 0) dup = 1;
    if (dup) continue;
    if (g_nbake == g_capbake) {
      g_capbake = g_capbake ? g_capbake * 2 : 8;
      g_bake = realloc(g_bake, (size_t)g_capbake * sizeof *g_bake);
      if (!g_bake) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    }
    char *abs = realpath(path, NULL);
    g_bake[g_nbake++] = (BakeConst){ abs ? abs : strdup(path), strdup(shown), line, strdup(name), NULL, 0, NULL };
  }
  return 1;
}

int bake_stage0_mark(const char *shown, int line) {
  if (!g_bake_nmarks || !shown) return -1;
  char *abs = realpath(shown, NULL);
  int at = -1;
  for (int i = 0; abs && at < 0 && i < g_bake_nmarks; i++) {
    const char *colon = strrchr(g_bake_marks[i], ':');
    if (colon && atoi(colon + 1) == line && strlen(abs) == (size_t)(colon - g_bake_marks[i]) &&
        strncmp(abs, g_bake_marks[i], (size_t)(colon - g_bake_marks[i])) == 0) at = i;
  }
  free(abs);
  return at;
}
