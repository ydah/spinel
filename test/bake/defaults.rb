# A baked Hash keeps its default (Hash.new(0)): a missing key answers it.
require_relative "lib/defaults"

GC.start
p Defaults::COUNTS, Defaults::COUNTS["z"], Defaults::COUNTS.default
p Defaults::FROZEN["z"], Defaults::FROZEN.frozen?
p Defaults::NAMES, Defaults::NAMES["z"], Defaults::NAMES.default
p Defaults::SQUARES, Defaults::SQUARES[9], Defaults::SQUARES.default
p Defaults::WORDS, Defaults::WORDS[9], Defaults::WORDS.default
