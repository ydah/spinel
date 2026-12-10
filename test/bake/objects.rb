require_relative "lib/objects"
p Objects::ORIGIN.x + Objects::ORIGIN.y
p Objects::SHARED
Objects::SHARED[0] << 3
p Objects::SHARED[1]
p Objects::SHARED.frozen?
