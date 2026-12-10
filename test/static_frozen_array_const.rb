# A constant's frozen Array literal of Integers, Floats or Strings is a
# static object whose elements lie in read-only memory (B3,
# docs/internals/bake.md): each read works, and each write raises
# FrozenError before it touches an element.
INTS = [5, -3, 12, 0, 7].freeze
FLOATS = [2.5, -1.0, 0.25].freeze
NAMES = %w[pear apple fig].freeze

p INTS, FLOATS, NAMES
p INTS.frozen?, FLOATS.frozen?, NAMES.frozen?
p INTS.sum, INTS.min, INTS.max, INTS.sort, INTS.reverse, INTS.first, INTS.last(2)
p INTS.include?(12), INTS.index(0), INTS.map { |x| x * 2 }, INTS.select(&:positive?)
p INTS.sort.bsearch { |x| x >= 6 }, INTS.minmax, INTS.sum { |x| x * x }, INTS.each_slice(2).to_a
p FLOATS.sum, FLOATS.sort, FLOATS.max, FLOATS.map { |x| x * 2 }
p NAMES.sort, NAMES.join("-"), NAMES.map(&:upcase), NAMES.include?("fig"), NAMES.index("apple")
p INTS == [5, -3, 12, 0, 7], INTS.hash == [5, -3, 12, 0, 7].hash, INTS.dup.frozen?
d = INTS.dup
d << 1
p d, INTS
s = NAMES.dup
s[0] = "kiwi"
p s, NAMES

def try(name)
  yield
  puts "#{name}: no error"
rescue FrozenError
  puts "#{name}: FrozenError"
end
try("<<") { INTS << 1 }
try("[]=") { INTS[0] = 1 }
try("sort!") { INTS.sort! }
try("map!") { INTS.map! { |x| x } }
try("pop") { INTS.pop }
try("shift") { INTS.shift }
try("unshift") { INTS.unshift(1) }
try("clear") { INTS.clear }
try("fill") { INTS.fill(0) }
try("reverse!") { INTS.reverse! }
try("concat") { INTS.concat([1]) }
try("delete") { INTS.delete(5) }
try("float <<") { FLOATS << 1.0 }
try("float []=") { FLOATS[0] = 1.0 }
try("float sort!") { FLOATS.sort! }
try("str <<") { NAMES << "x" }
try("str []=") { NAMES[0] = "x" }
try("str sort!") { NAMES.sort! }
GC.start
p INTS, FLOATS, NAMES
