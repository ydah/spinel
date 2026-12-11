# Uses the objects of unit geo without knowing their classes. Its own
# class Tag answers the same operators, so this unit sets the hooks too.
class Tag
  include Comparable
  attr_reader :s
  def initialize(s) = @s = s
  def <=>(o) = s <=> o.s
  def ==(o) = o.is_a?(Tag) && s == o.s
  def eql?(o) = self == o
  def hash = s.hash
  def to_s = s
  def weight = s.size
  attr_accessor :mark
  def to_str = s
end

Tag.new("a") == Tag.new("a")
Tag.new("a").eql?(Tag.new("b"))

module Shop
  def self.tags
    p [Tag.new("b"), Tag.new("a")].sort.map(&:to_s)
    p({ Tag.new("a") => 1 }[Tag.new("a")])
  end

  def self.check(xs)
    tags
    p xs[0] == xs[1]
    p [xs[0]].include?(xs[1])
    p [xs[2], xs[3]].sort.map(&:to_s)
    p({ xs[2] => 1 }[xs[4]])
    p [xs[2], xs[4]].uniq.size
    p [xs[2], xs[3]].max.to_s
    puts "ver " + xs[2]
    p (5 + xs[2]).to_s
    p xs[5].to_a
    p xs[5].sort
    p xs[5].map { |x| x * 10 }
    p xs[5].select { |x| x > 1 }
    p xs[0].to_a
    p xs[0]
    p xs[2].inspect.start_with?("#<Ver")
    p [Tag.new("abc"), xs[2]].map { |x| x.weight }
    ys = [Tag.new("x"), xs[2]]
    ys.each { |o| o.mark = 7 }
    p ys.map(&:mark)
  end

  def self.rescue_it(geo)
    geo.fail!
  rescue => e
    p [e.class.name, e.message]
  end
end
