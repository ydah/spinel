/* Two units and a root kernel in one process (docs/internals/unit.md). */
#include <stdio.h>
#include <string.h>
#include "geo.h"
#include "shop.h"

void root_init(void);

/* the class value of the module `name` of a unit, found by its name */
static sp_RbVal module_of(const char *(*to_s)(sp_Class), int base, const char *name) {
  for (int i = base; i < base + 64; i++)
    if (!strcmp(to_s((sp_Class){i, NULL}), name)) return sp_box_class((sp_Class){i, NULL});
  fprintf(stderr, "no %s\n", name);
  exit(1);
}

static void show(const char *what, sp_RbVal v) { printf("%s: %s\n", what, sp_poly_inspect(v)); }

int main(void) {
  root_init();
  geo_init();
  shop_init();
  sp_RbVal geo = module_of(geo_class_to_s, 100, "Geo"), shop = module_of(shop_class_to_s, 200, "Shop");
  sp_RbVal out, pr, sym, pt, args[2];
  args[0] = sp_box_int(3); args[1] = sp_box_int(4);
  if (!geo_ext_send(geo, "point", 2, args, &pt)) puts("no point");
  SP_GC_ROOT_RBVAL(pt);
  printf("geo point: %s %s\n", sp_poly_class_name(pt), sp_poly_to_s(pt));
  shop_ext_send(shop, "show", 1, &pt, &out); show("shop shows it", out);
  sp_RbVal one = sp_box_int(1), spt;
  shop_ext_send(shop, "point", 1, &one, &spt);
  SP_GC_ROOT_RBVAL(spt);
  shop_ext_send(spt, "n", 0, NULL, &out);
  printf("shop point: %s %s\n", sp_poly_class_name(spt), sp_poly_inspect(out));
  geo_ext_send(geo, "tag", 0, NULL, &sym);
  shop_ext_send(shop, "same", 1, &sym, &out); show("same symbol", out);
  geo_ext_send(geo, "names", 0, NULL, &out); show("names", out);
  geo_ext_send(geo, "hand", 0, NULL, &pr);
  SP_GC_ROOT_RBVAL(pr);
  shop_ext_send(shop, "guard", 1, &pr, &out); show("guard", out);
  geo_ext_send(geo, "thrower", 0, NULL, &pr);
  shop_ext_send(shop, "catcher", 1, &pr, &out); show("catch", out);
  geo_ext_send(geo, "upcaser", 0, NULL, &pr);
  shop_ext_send(shop, "apply", 1, &pr, &out); show("to_proc", out);
  geo_ext_send(geo, "keep", 0, NULL, &out); show("geo keep", out);
  shop_ext_send(shop, "keep", 0, NULL, &out); show("shop keep", out);
  return 0;
}
