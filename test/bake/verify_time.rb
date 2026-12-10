# bake-flags: --bake-allow=time --bake-verify
require_relative "lib/clock"
p Clock::NOW > 0
