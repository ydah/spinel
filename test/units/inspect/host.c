/* The host and the root hold no Array or Hash; the unit prints them. */
#include <stdio.h>
#include <string.h>
#define SP_TU_NO_POLY_VALUES 1   /* this file installs no hooks */
#include "cart.h"

void root_init(void);

int main(void) {
  root_init();
  cart_init();
  sp_RbVal out;
  for (int i = 100; i < 164; i++)
    if (!strcmp(cart_class_to_s((sp_Class){i, NULL}), "Cart")) {
      cart_ext_send(sp_box_class((sp_Class){i, NULL}), "show", 0, NULL, &out);
      return 0;
    }
  return 1;
}
