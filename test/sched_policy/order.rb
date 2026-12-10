# Four threads push onto one Queue: the order of the values depends only on
# the schedule, so one seed always prints one order.
q = Queue.new
ts = 4.times.map { |i| Thread.new { 3.times { |j| q << "#{i}.#{j}" } } }
ts.each(&:join)
out = []
out << q.pop until q.empty?
puts out.join(" ")
