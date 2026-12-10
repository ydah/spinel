# Builtin calls on an Array and a Hash: a write for a call that changes the
# receiver (BOPF_WRITES_RECV), a read for the others.
list = []
h = {}
t = Thread.new do
  3.times { |i| list << i }
  h["n"] = list.size
end
t.join
puts list.sum
puts h["n"]
