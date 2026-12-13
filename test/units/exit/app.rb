# The end of a program of units is main's: threads that never ran run,
# the at_exit hooks run while the others live, then those are ended.
at_exit { puts "hook #{$!.inspect}"; exit 7 }
Thread.new { puts "never ran before main ended" }
Thread.new do
  loop { Thread.pass }
ensure
  puts "passer ensure"
end
Thread.pass
puts "main done"
