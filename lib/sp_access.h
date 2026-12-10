/* --instrument=access: the program calls sp_acc_read or sp_acc_write before
   an access to memory another thread may share: an instance variable, a
   class-level instance variable, or the contents of an Array or a Hash a
   builtin call reads or writes (BOPF_WRITES_RECV). SITE indexes
   sp_acc_sites, one "file:line" per site. The program's own definitions are
   weak and do nothing; a tool (a race detector) links strong ones. */
#ifndef SP_ACCESS_H
#define SP_ACCESS_H
void sp_acc_read(const void *addr, int site);
void sp_acc_write(const void *addr, int site);
extern const char *const sp_acc_sites[];
extern const int sp_acc_nsites;
#endif
