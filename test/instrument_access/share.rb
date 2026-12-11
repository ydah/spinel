# Only what threads can reach is recorded: the Array handed to Thread.new
# and what a Queue carries are shared, an Array a method makes and drops
# is not, and an object stored into a shared one becomes shared too.
class Box
  def initialize; @items = []; end
  def put(x); @items << x; end
  def size; @items.size; end
end

def scratch
  tmp = []
  3.times { |i| tmp << i }
  tmp.size
end

data = [1, 2, 3]
box = Box.new
q = Queue.new
t = Thread.new(data) do |d|
  d << 4
  b = q.pop
  b.put(:late)
  scratch
end
box.put(:early)
q << box
t.join
puts data.size, box.size, scratch
