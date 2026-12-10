# Thread start, end and join, seen by the event hooks tracer
ts = 3.times.map { |i| Thread.new(i) { |n| n * 10 } }
ts.each(&:join)
puts ts.map(&:value).sum
t = Thread.new { :done }
p t.join(5).value
