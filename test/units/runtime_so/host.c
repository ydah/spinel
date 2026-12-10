/* The unit shop loaded at run time (dlopen) into a host linked with the
   runtime and the unit geo. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include "geo.h"
#include "shop.h"

void root_init(void);

static sp_RbVal module_of(const char *(*to_s)(sp_Class), int base, const char *name) {
  for (int i = base; i < base + 64; i++)
    if (!strcmp(to_s((sp_Class){i, NULL}), name)) return sp_box_class((sp_Class){i, NULL});
  fprintf(stderr, "no %s\n", name);
  exit(1);
}
static void show(const char *what, sp_RbVal v) { printf("%s: %s\n", what, sp_poly_inspect(v)); }

int main(int argc, char **argv) {
  (void)argc;
  root_init();
  geo_init();
  void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!h) { fprintf(stderr, "%s\n", dlerror()); return 1; }
  void (*init)(void) = (void (*)(void))dlsym(h, "shop_init");
  int (*send)(sp_RbVal, const char *, int, const sp_RbVal *, sp_RbVal *) =
    (int (*)(sp_RbVal, const char *, int, const sp_RbVal *, sp_RbVal *))dlsym(h, "shop_ext_send");
  const char *(*to_s)(sp_Class) = (const char *(*)(sp_Class))dlsym(h, "shop_class_to_s");
  init();
  sp_RbVal geo = module_of(geo_class_to_s, 100, "Geo"), shop = module_of(to_s, 200, "Shop");
  sp_RbVal out, pr, sym;
  geo_ext_send(geo, "tag", 0, NULL, &sym);
  send(shop, "same", 1, &sym, &out); show("same symbol", out);
  geo_ext_send(geo, "hand", 0, NULL, &pr);
  SP_GC_ROOT_RBVAL(pr);
  send(shop, "guard", 1, &pr, &out); show("guard", out);
  send(shop, "keep", 0, NULL, &out); show("shop keep", out);
  return 0;
}
