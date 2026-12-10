class Pt
  attr_reader :x, :y
  def initialize(x, y)
    @x = x
    @y = y
  end
end

module Objects
  def self.ring
    a = [1, 2]
    [a, a]
  end

  # spinel: bake
  ORIGIN = Pt.new(3, 4)
  # spinel: bake
  SHARED = ring.freeze
end
