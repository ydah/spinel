# The value of the test of the Marshal reader (tools/bake_check.sh): CRuby
# wrote cruby.m with --enable-frozen-string-literal, spinel writes its own.

def walk(v, out, seen)
  if v.is_a?(Array) || v.is_a?(Hash)
    return out if seen.key?(v.object_id)
    seen[v.object_id] = true
  end
  out << (v.frozen? ? "1" : "0")
  if v.is_a?(Array)
    v.each { |e| walk(e, out, seen) }
  elsif v.is_a?(Hash)
    v.each { |k, x| walk(k, out, seen); walk(x, out, seen) }
  end
  out
end
class Pt
  def initialize(x, y); @x = x; @y = y; end
end
a = [1, +"s"]
a << a
s = "shared"
h = {"k" => [s, s, 2.5, 2.5, 10**30, -(2**70), 1..3, 1.0...2.0, :sym, :sym, nil, true, false, -7, 1 << 40, Float::INFINITY, "日本"], "a" => a,
     :p => Pt.new(1, [s].freeze), "fz" => [1, 2].freeze}
File.binwrite(ARGV[0], Marshal.dump(h))
File.write(ARGV[0] + ".flags", walk(h, +"", {}))
