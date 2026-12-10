# A unit linked into the host. Its init starts a thread that runs until
# Bg.finish stops it.
$bg_stop = Queue.new
$bg_count = 0
$bg_thread = Thread.new do
  while $bg_stop.empty?
    $bg_count += 1
    s = "bg#{$bg_count}"
    Thread.pass if s.size > 100
  end
  $bg_count
end

module Bg
  def self.finish
    $bg_stop << :stop
    $bg_thread.value > 0
  end
end
