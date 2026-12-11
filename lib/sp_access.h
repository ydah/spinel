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
/* N objects became shared at WHERE ("file:line", or "Queue#push"): a
   Thread.new, a push, or a store into a shared object or a global. Weak:
   the runtime's does nothing. */
void sp_acc_share_hook(const char *where, long n);

#ifdef SP_RUNTIME_H   /* (the program, which has the Array types) */
/* An access to a slot of object o (an instance variable's object, a
   captured local's cell, a container) is recorded only when o is shared
   (sp_share, lib/sp_gc.c), or when SPINEL_ACC_ALL=1. */
static inline int sp_acc_shared(const void *o) {
#ifdef SP_GC_NONE
  (void)o; return 1;
#else
  return sp_acc_all || (o && ((const sp_gc_hdr *)o - 1)->shared);
#endif
}
static inline void sp_acc_read_if(const void *o, const void *addr, int site) {
  if (sp_acc_shared(o)) sp_acc_read(addr, site);
}
static inline void sp_acc_write_if(const void *o, const void *addr, int site) {
  if (sp_acc_shared(o)) sp_acc_write(addr, site);
}
/* A boxed receiver's Array or Hash, NULL for any other value. */
static inline void *sp_acc_poly_obj(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id)) ? v.v.p : NULL;
}
static inline void sp_acc_poly(sp_RbVal v, int write, int site) {
  void *o = sp_acc_poly_obj(v);
  if (o && sp_acc_shared(o)) { if (write) sp_acc_write(o, site); else sp_acc_read(o, site); }
}
/* Before a store of v into o: v, and what it reaches, is shared when o is. */
static inline void sp_acc_store_obj(const void *o, const void *v, int site) {
#ifndef SP_GC_NONE
  if (o && v && ((const sp_gc_hdr *)o - 1)->shared) {
    long n = sp_share((void *)v);
    if (n) sp_acc_share_hook(sp_acc_sites[site], n);
  }
#endif
}
static inline void sp_acc_store_val(const void *o, sp_RbVal v, int site) {
#ifndef SP_GC_NONE
  if (o && ((const sp_gc_hdr *)o - 1)->shared) {
    long n = sp_share_rbval(v);
    if (n) sp_acc_share_hook(sp_acc_sites[site], n);
  }
#endif
}
/* After a store into o, or into a global: what it holds is shared too. */
static inline void sp_acc_reshare(const void *o, int site) {
  long n = sp_share_children((void *)o);
  if (n) sp_acc_share_hook(sp_acc_sites[site], n);
}
static inline void sp_acc_reshare_globals(int site) {
  long n = sp_share_globals();
  if (n) sp_acc_share_hook(sp_acc_sites[site], n);
}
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
