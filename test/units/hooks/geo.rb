# A unit whose objects answer ==, hash, <=>, coerce and the conversions
# with their own methods; unit shop uses them as values it does not know.
P = Struct.new(:x, :y)

class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def ==(o) = o.is_a?(Ver) && n == o.n
  def eql?(o) = self == o
  def hash = n.hash
  def to_s = "v#{n}"
  def weight = n * 10
  attr_accessor :mark
  def to_str = to_s
  def coerce(x) = [Ver.new(x), self]
  def +(o) = Ver.new(n + (o.is_a?(Ver) ? o.n : o))
end

class Bag
  include Enumerable
  def initialize(a) = @a = a
  def each(&b) = @a.each(&b)
end

class GeoError < StandardError
  def message = "geo failed"
end

# A unit with no interface infers its methods from its own calls: these
# give Ver's operators a Ver.
Ver.new(1) == Ver.new(1)
Ver.new(1).eql?(Ver.new(2))
Ver.new(1) <=> Ver.new(2)

module Geo
  def self.items = [P.new(1, 2), P.new(1, 2), Ver.new(3), Ver.new(1), Ver.new(3), Bag.new([3, 1, 2])]
  def self.fail! = raise(GeoError)
end
