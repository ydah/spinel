# bake-flags: --bake-allow=ENV:BAKE_GREETING
require_relative "lib/greeting"
puts Greeting::TEXT
