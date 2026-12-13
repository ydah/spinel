# B4 and B7: a frozen baked Array of Integers, Floats or Strings is a static
# object; a baked Hash of Strings to Integers is built straight from its
# pairs. Each acts as the value would.
require_relative "lib/static"

def try(name)
  yield
  puts "#{name}: no error"
rescue FrozenError
  puts "#{name}: FrozenError"
end

p St::INTS, St::FLOATS, St::NAMES
p St::INTS.frozen?, St::FLOATS.frozen?, St::NAMES.frozen?, St::NAMES.map(&:frozen?)
p St::INTS.sum, St::FLOATS.max, St::NAMES.sort
try("INTS <<") { St::INTS << 1 }
try("FLOATS []=") { St::FLOATS[0] = 1.0 }
try("NAMES <<") { St::NAMES << "x" }
try("NAMES[0] <<") { St::NAMES[0] << "x" }
St::LOOSE << 4
p St::LOOSE, St::LOOSE.frozen?
p St::WORDS, St::WORDS.frozen?, St::WORDS["y"], St::WORDS.keys.map(&:frozen?)
try("WORDS []=") { St::WORDS["w"] = 3 }
St::OPEN["j"] = 2
p St::OPEN, St::OPEN.frozen?
GC.start
p St::INTS, St::NAMES, St::WORDS.size
p St::TWINS, St::TWINS[0].equal?(St::TWINS[1]), St::SAME[0].equal?(St::SAME[1])
p St::TWINS[0].equal?(St::TWIN[0]), St::TWIN[0].equal?("x"), { "x" => 1 }[St::TWIN[0]], St::TWIN[0].hash == "x".hash, -St::TWIN[0] == "x"
