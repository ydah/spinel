# Mutex, Queue and ConditionVariable, seen by the event hooks tracer
m = Mutex.new
count = 0
ts = 2.times.map { Thread.new { 5.times { m.synchronize { count += 1 } } } }
ts.each(&:join)
puts count

q = Queue.new
consumer = Thread.new { 3.times.map { q.pop } }
3.times { |i| q << i }
p consumer.value

cv = ConditionVariable.new
ready = false
waiter = Thread.new do
  m.synchronize do
    cv.wait(m) until ready
    :woken
  end
end
Thread.pass until waiter.status == "sleep"
m.synchronize { ready = true; cv.signal }
p waiter.value
