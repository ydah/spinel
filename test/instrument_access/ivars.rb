# Instance variable reads and writes, plain, operator, ||= and in value
# position, of an object a thread has seen (sp_share).
class Point
  def initialize(x)
    @x = x
    @label = nil
  end

  def move(d)
    @x += d
  end

  def label
    @label ||= "p#{@x}"
  end

  def x
    @x
  end
end

pt = Point.new(1)
Thread.new { pt }.join   # shared from here on: only these accesses count
3.times { pt.move(2) }
puts pt.label
puts pt.label
puts pt.x
