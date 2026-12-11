/* --instrument=access: the program calls sp_acc_read or sp_acc_write before
   an access to memory another thread may share: an instance variable, a
   class-level instance variable, or the contents of an Array or a Hash a
   builtin call reads or writes (BOPF_WRITES_RECV), or one element of an
   Array (sp_acc_elem). SITE indexes
   sp_acc_sites, one "file:line" per site. The program's own definitions are
   weak and do nothing; a tool (a race detector) links strong ones. */
#ifndef SP_ACCESS_H
#define SP_ACCESS_H
void sp_acc_read(const void *addr, int site);
void sp_acc_write(const void *addr, int site);
/* A method's frame: enter answers the depth before it, and leave (a
   cleanup) ends every frame above that depth, so a frame a raise skipped
   ends with the first one out that returns. SITE is the def's place. */
long sp_acc_enter(int site);
void sp_acc_leave(long *depth);
extern const char *const sp_acc_sites[];
extern const int sp_acc_nsites;

#ifdef SP_RUNTIME_H   /* (the program, which has the Array types) */
/* The address of element i of an Array, as `[]` and `[]=` find it, or the
   Array itself for an index outside it (an `[]=` there grows the Array)
   and for a kind with no element slots of its own. */
#define SP_ACC_ELEM_FN(T, EXPR) \
  static inline const void *sp_acc_elem_##T(sp_##T *a, sp_int i) { \
    if (!a) return a; \
    if (i < 0) i += a->len; \
    if (i < 0 || i >= a->len) return a; \
    return EXPR; \
  }
SP_ACC_ELEM_FN(IntArray, &a->data[a->start + i])
SP_ACC_ELEM_FN(FloatArray, &a->data[i])
SP_ACC_ELEM_FN(PtrArray, &a->data[i])
SP_ACC_ELEM_FN(StrArray, &a->data[i])
SP_ACC_ELEM_FN(PolyArray, &a->data[i])
static inline const void *sp_acc_elem_any(const void *a, sp_int i) { (void)i; return a; }
#define sp_acc_elem(a, i) _Generic((a), \
  sp_IntArray *: sp_acc_elem_IntArray, sp_FloatArray *: sp_acc_elem_FloatArray, \
  sp_PtrArray *: sp_acc_elem_PtrArray, sp_StrArray *: sp_acc_elem_StrArray, \
  sp_PolyArray *: sp_acc_elem_PolyArray, default: sp_acc_elem_any)((a), (i))
/* Does Hash h have a default block? `h[k]` then runs it, and the block
   commonly stores into h (`Hash.new { |h, k| h[k] = [] }`): a write. */
#define SP_ACC_DPROC_FN(T) \
  static inline int sp_acc_dproc_##T(sp_##T *h) { return h && h->dproc; }
SP_ACC_DPROC_FN(StrPolyHash)
SP_ACC_DPROC_FN(SymPolyHash)
SP_ACC_DPROC_FN(PolyPolyHash)
static inline int sp_acc_dproc_any(const void *h) { (void)h; return 0; }
#define sp_acc_hash_dproc(h) _Generic((h), \
  sp_StrPolyHash *: sp_acc_dproc_StrPolyHash, sp_SymPolyHash *: sp_acc_dproc_SymPolyHash, \
  sp_PolyPolyHash *: sp_acc_dproc_PolyPolyHash, default: sp_acc_dproc_any)(h)
#endif
#endif
