# A7: each baked constant takes the kind of its value, not the kind
# inference gives its code: narrower (BYNAME, ONLY_INTS, NOTHING) or
# wider (MAYBE_NIL, NIL_VALUE). make bake-test checks --emit-types too.
require_relative "lib/types"
p T::BYNAME, T::BYNAME["y"] + 1
p T::ONLY_INTS.sum
p T::MIXED
p T::POINT.x + T::POINT.y
p T::POINTS.map { |q| q.x * q.y }
p T::WITH_NIL.compact.sum
p T::NOTHING
p T::NIL_VALUES
p T::BY_SYM
p T::INT_INT[2] + 1, T::INT_STR[3] + "!", T::STR_STR["b"] + "?"
p T::FLOATS.sum
p T::FRANGE.include?(1.0), T::SRANGE.to_a, T::ENDLESS.first(2)
p T::BIG
p T::FLAG
p T::NEST.flatten.sum
p T::MAYBE_NIL, T::NIL_VALUE
p T::CYCLE.size, T::CYCLE[1].equal?(T::CYCLE)
