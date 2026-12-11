# Access instrumentation

`spinel --instrument=access prog.rb` compiles a program that calls a hook
before each access to memory another thread may share. A tool links its own
definitions of the hooks (a race detector, a profiler of shared state). The
option implies `-g`. It is refused for wasm32 and newlib targets, which have
no threads.

## The interface (lib/sp_access.h)

| Name | What |
|------|------|
| `void sp_acc_read(const void *addr, int site)` | before a read of `addr` |
| `void sp_acc_write(const void *addr, int site)` | before a write of `addr` |
| `long sp_acc_enter(int site)` | a method begins; answers the depth before it |
| `void sp_acc_leave(long *depth)` | a method ends (a cleanup); ends every frame above `*depth` |
| `const char *const sp_acc_sites[]` | `"file:line"` of each site |
| `const int sp_acc_nsites` | the number of sites |

The generated program defines the hooks as weak functions that do
nothing, so it links and runs without a tool. A method's frame site is its
`def`. A raise that leaves a method skips its cleanup; the next method out
that returns ends the skipped frames (it passes the depth it began at).

## What is instrumented

| Access | addr | Emitter |
|--------|------|---------|
| instance variable read | the field (or the class-level static) | `emit_ivar_cvar_gvar_expr` |
| global and class variable read | the variable | `emit_ivar_cvar_gvar_expr` |
| read of a local a block captures (a cell) | the cell | `emit_expr` (`acc_cell_ref`) |
| write of any of the above, `+=` (read and write) | the slot | `emit_stmt_inner` (`acc_var_ref`) |
| `||=`, `&&=` | read, then a write only if the slot changed | `emit_stmt_inner`, `emit_expr` |
| a builtin call on an Array, a Hash or a String a variable names | the object; a write when the row has `BOPF_WRITES_RECV` | `acc_call_text` |
| `a[i]`, `a.at(i)`, `a[i] = v` on an Array, Integer `i` | a read of the Array, and the element (`sp_acc_elem`) | `acc_call_text` |
| `h[k]` on a Hash with a default block | a write: the block may store | `acc_call_text` |
| an `attr_reader` or `attr_writer` call, `obj.x += v` | the field | `acc_call_text` |

A String is instrumented only when its variable holds a handle (a String
the program changes); the address is the handle. Per-element addresses let
threads that fill their own elements of one Array run without a report; a
call that may move the elements (`<<`, `insert`) writes the Array.

Locals no block captures are a thread's own and are not instrumented.
Frozen objects are not checked: no write reaches them, so no pair of their
accesses is a race. Calls whose receiver is not a variable or a constant,
Struct members, and the elements of a Hash (one address per Hash) are not
instrumented one by one.

`tools/access_count.c` is a demo tool: it counts the accesses of each site
(`make instrument-access-test`).
