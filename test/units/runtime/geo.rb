class Point
  def initialize(x, y)
    @x = x
    @y = y
  end

  def to_s = "(#{@x}, #{@y})"
end

class GeoError < StandardError; end

module Geo
  def self.point(x, y) = Point.new(x, y)
  def self.hand = -> { raise GeoError, "from geo" }
  def self.tag = :shared
  def self.names = [:a, :b].map(&:to_s)
end

$geo_keep = ["geo", "global"]

module Geo
  def self.thrower = -> { throw :done, 42 }
  def self.upcaser = :upcase.to_proc
  def self.keep
    GC.start
    $geo_keep.join(" ")
  end
end

at_exit { puts "geo at_exit" }
