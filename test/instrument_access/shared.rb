# The state threads share besides instance variables: a global, a class
# variable, a local a block captures, a String, an attr_accessor's field,
# and an Array's elements, each touched once in a thread.
$total = 0
class Counter
  @@hits = 0
  attr_accessor :n
  def initialize; @n = 0; end
  def self.hit; @@hits += 1; end
  def self.hits; @@hits; end
end
c = Counter.new
count = 0
s = +""
slots = [0, 0]
t = Thread.new do
  count += 1
  $total += 1
  Counter.hit
  c.n += 1
  s << "x"
  slots[1] = 7
end
t.join
puts count, $total, Counter.hits, c.n, s.size, slots[1]
