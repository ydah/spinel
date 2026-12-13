# `a[i] op= v`, `h[k] ||= v` on a shared Array and Hash: op= is a read and
# a write of what `[]=` touches (the element, or the Hash); ||= and &&= are
# a read, and a write only when they store.
slots = [0, 0]
h = {}
memo = [1]
t = Thread.new do
  3.times { slots[0] += 1 }
  2.times { |i| h[i] ||= i * 10 }
  2.times { memo[0] ||= 2 }
  memo[0] &&= 3
end
t.join
p slots
p h
p memo
