/* unit shop applies ==, hash, <=>, coerce and the conversions to objects
   of unit geo: the runtime passes each to geo's hooks. */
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

int main(void) {
  root_init();
  geo_init();
  shop_init();
  sp_RbVal geo = module_of(geo_class_to_s, 100, "Geo"), shop = module_of(shop_class_to_s, 200, "Shop");
  sp_RbVal xs, out;
  geo_ext_send(geo, "items", 0, NULL, &xs);
  SP_GC_ROOT_RBVAL(xs);
  shop_ext_send(shop, "check", 1, &xs, &out);
  shop_ext_send(shop, "rescue_it", 1, &geo, &out);
  return 0;
}
