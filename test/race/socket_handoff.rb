# Data through a socket pair orders the writer before the reader, by
# IO#write / #read and by Socket#send / #recv: no race.
require "socket"
a, b = UNIXSocket.pair
first = [0]
second = [0]
t = Thread.new do
  first[0] = 42
  a.write("x")
  second[0] = 43
  a.send("y", 0)
end
b.read(1)
p first[0]
b.recv(1)
p second[0]
t.join
