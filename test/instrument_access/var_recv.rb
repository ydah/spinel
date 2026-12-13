# A builtin call on an Array or a Hash held in a global or a class
# variable: the container (and an element) is accessed as for a local.
$tbl = [0]
class Stats
  @@seen = {}
  def self.see(k) = @@seen[k] = true
  def self.size = @@seen.size
end
t = Thread.new do
  2.times { $tbl[0] = $tbl[0] + 1 }
  Stats.see("a")
end
t.join
p $tbl
p Stats.size
