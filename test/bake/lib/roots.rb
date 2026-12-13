module Roots
  def self.mixed
    a = ["s".dup, nil, 22.5]
    e = []
    a << e
    a.freeze
    [a, e, [].freeze, "t".dup, [:y, 253]]
  end

  # spinel: bake
  MIXED = mixed
  # spinel: bake
  INTS = [[8].freeze, ["e".freeze, 1, 7]].freeze
end
