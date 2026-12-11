# Sleeps and timed waits under a policy run on the virtual clock: the order
# follows the deadlines, and the time the program reads is the time it
# slept, whatever the machine does meanwhile.
log = Queue.new
t0 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
ts = [0.3, 0.1, 0.2].each_with_index.map do |d, i|
  Thread.new do
    sleep d
    log << i
  end
end
q = Queue.new
waiter = Thread.new { q.pop(timeout: 0.25) }
ts.each(&:join)
p waiter.value
p 3.times.map { log.pop }
elapsed = Process.clock_gettime(Process::CLOCK_MONOTONIC) - t0
p elapsed >= 0.3 && elapsed < 0.31
