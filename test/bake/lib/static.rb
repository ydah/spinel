module St
  # spinel: bake
  INTS = (1..5).map { |i| i * i }.freeze
  # spinel: bake
  FLOATS = [0.5, 1.5, -2.25].map { |x| x * 2 }.freeze
  # spinel: bake
  NAMES = %w[b a c].map { |s| (s * 2).freeze }.freeze
  # spinel: bake
  LOOSE = [1, 2, 3]
  # spinel: bake
  WORDS = %w[x y z].each_with_index.to_h.freeze
  # spinel: bake
  OPEN = { "k" => 1 }
  # spinel: bake
  TWINS = %w[x x].map { |s| s.dup.freeze }.freeze
  # spinel: bake
  TWIN = %w[x].map { |s| s.dup.freeze }.freeze
  # spinel: bake
  SAME = ["y".dup.freeze].then { |a| (a + a).freeze }
end
