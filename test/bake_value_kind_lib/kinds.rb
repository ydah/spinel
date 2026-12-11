def pick(k) = k == 1 ? [1, 2] : ["a", :b]

module Kinds
  # spinel: bake
  BYNAME = %w[x y z].each_with_index.to_h.freeze
  # spinel: bake
  ONLY_INTS = pick(1)
  # spinel: bake
  MAYBE_NIL = [1, 2].map { |v| v > 1 ? v : nil }
  # spinel: bake
  NIL_VALUE = { "a" => 1, "b" => 2 }.transform_values { |v| v > 1 ? v : nil }
end
