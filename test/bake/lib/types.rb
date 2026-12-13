class Pt
  attr_reader :x, :y
  def initialize(x, y)
    @x = x
    @y = y
  end
end

def pick(k) = k == 1 ? [1, 2] : ["a", :b]
def find(h, k) = h[k]
def count(n) = n.times.map { |i| i.even? ? i : i.to_s }

def cycle
  a = [1]
  a << a
  a
end

module T
  # spinel: bake
  BYNAME = %w[x y z].each_with_index.to_h.freeze
  # spinel: bake
  ONLY_INTS = pick(1)
  # spinel: bake
  MIXED = count(3)
  # spinel: bake
  POINT = Pt.new(3, 4)
  # spinel: bake
  POINTS = [Pt.new(1, 2), Pt.new(5, 6)]
  # spinel: bake
  WITH_NIL = [1, nil, 3]
  # spinel: bake
  NOTHING = find({ "a" => 1 }, "b")
  # spinel: bake
  NIL_VALUES = { "a" => nil, "b" => 2 }
  # spinel: bake
  BY_SYM = { a: 1, b: "two" }
  # spinel: bake
  INT_INT = (1..3).to_h { |i| [i, i * i] }
  # spinel: bake
  INT_STR = (1..3).to_h { |i| [i, i.to_s] }
  # spinel: bake
  STR_STR = %w[a b].to_h { |s| [s, s.upcase] }
  # spinel: bake
  FLOATS = (1..3).map { |i| i / 2.0 }
  # spinel: bake
  FRANGE = (0.5..1.5)
  # spinel: bake
  SRANGE = ("a".."e")
  # spinel: bake
  ENDLESS = (3..)
  # spinel: bake
  BIG = 3**50
  # spinel: bake
  FLAG = 3 > 2
  # spinel: bake
  NEST = [[1, 2], [3]]
  # spinel: bake
  MAYBE_NIL = [1, 2].map { |v| v > 1 ? v : nil }
  # spinel: bake
  NIL_VALUE = { "a" => 1, "b" => 2 }.transform_values { |v| v > 1 ? v : nil }
  # spinel: bake
  CYCLE = cycle
end

