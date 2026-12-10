/* A threaded host: the unit bg (linked) runs a thread while the unit work
   (loaded with dlopen) starts threads of its own and allocates. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include "bg.h"

void root_init(void);
typedef int (*send_fn)(sp_RbVal, const char *, int, const sp_RbVal *, sp_RbVal *);

static sp_RbVal module_of(const char *(*to_s)(sp_Class), int base, const char *name) {
  for (int i = base; i < base + 64; i++)
    if (!strcmp(to_s((sp_Class){i, NULL}), name)) return sp_box_class((sp_Class){i, NULL});
  fprintf(stderr, "no %s\n", name);
  exit(1);
}

int main(int argc, char **argv) {
  (void)argc;
  root_init();
  bg_init();
  void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!h) { fprintf(stderr, "%s\n", dlerror()); return 1; }
  ((void (*)(void))dlsym(h, "work_init"))();
  send_fn send = (send_fn)dlsym(h, "work_ext_send");
  sp_RbVal work = module_of((const char *(*)(sp_Class))dlsym(h, "work_class_to_s"), 200, "Work");
  sp_RbVal out, arg;
  sp_int par = 0, text = 0;
  for (int i = 0; i < 50; i++) {
    arg = sp_box_int(4);
    send(work, "par", 1, &arg, &out);
    par += out.v.i;
    arg = sp_box_int(200);
    send(work, "text", 1, &arg, &out);
    text += out.v.i;
  }
  printf("par: %lld\n", (long long)par);
  printf("text: %lld\n", (long long)text);
  bg_ext_send(module_of(bg_class_to_s, 100, "Bg"), "finish", 0, NULL, &out);
  printf("bg ran: %s\n", sp_poly_inspect(out));
  return 0;
}
