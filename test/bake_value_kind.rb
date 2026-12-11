# A baked constant takes the kind of its value (docs/bake.md): narrower than
# the right side infers (BYNAME, ONLY_INTS) or wider (MAYBE_NIL, NIL_VALUE).
require_relative "bake_value_kind_lib/kinds"

p Kinds::BYNAME["y"] + 1, Kinds::BYNAME.frozen?
p Kinds::ONLY_INTS.sum * 2
p Kinds::MAYBE_NIL, Kinds::MAYBE_NIL.compact.sum
p Kinds::NIL_VALUE, Kinds::NIL_VALUE.values.compact
