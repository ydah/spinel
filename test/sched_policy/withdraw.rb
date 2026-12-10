# Two withdrawals look at the balance and then take from it, each step under
# the lock but not the two as one: some schedules overdraw.
balance = 100
m = Mutex.new
ts = 2.times.map do
  Thread.new do
    enough = m.synchronize { balance >= 60 }
    m.synchronize { balance -= 60 } if enough
  end
end
ts.each(&:join)
raise "overdrawn: #{balance}" if balance < 0
puts balance
