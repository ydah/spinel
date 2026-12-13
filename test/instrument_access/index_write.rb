# `a[i] op= v`, `h[k] ||= v` on a shared Array and Hash: each is a read and
# a write of what `[]=` touches (the element, or the Hash).
slots = [0, 0]
h = {}
t = Thread.new do
  3.times { slots[0] += 1 }
  2.times { |i| h[i] ||= i * 10 }
end
t.join
p slots
p h
