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
| `const char *const sp_acc_sites[]` | `"file:line"` of each site |
| `const int sp_acc_nsites` | the number of sites |

The generated program defines both hooks as weak functions that do
nothing, so it links and runs without a tool.

## What is instrumented

| Access | addr | Emitter |
|--------|------|---------|
| instance variable read | the field (or the class-level static) | `emit_ivar_cvar_gvar_expr` |
| instance variable write, `+=` (read and write) | the field | `emit_stmt_inner` |
| `||=`, `&&=` | read, then a write only if the slot changed | `emit_stmt_inner`, `emit_expr` |
| a builtin call on an Array or a Hash a local or an instance variable names | the object; a write when the row has `BOPF_WRITES_RECV` | `emit_stmt_inner`, `emit_expr` (`acc_call_recv`) |

Not instrumented yet: globals, class variables, locals captured by blocks,
Struct members, `attr_accessor` methods, Strings, and calls whose receiver
is not a variable.

`tools/access_count.c` is a demo tool: it counts the accesses of each site
(`make instrument-access-test`).
