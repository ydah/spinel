# Threads of a unit make new Symbols at once: the root kernel interns them
# for every unit, under its lock, and one name is one Symbol.
ts = 8.times.map do |t|
  Thread.new { (0...1000).map { |i| "s#{t}_#{i % 500}".to_sym } }
end
syms = []
ts.each { |t| syms.concat(t.value) }
p syms.size, syms.uniq.size
p syms.uniq.all? { |s| s.to_s.start_with?("s") }
