# spinel iface -- the interface of a unit, from its RBS (docs/units.md).
#
#   spinel iface SIG.rbs --base N [--unit NAME] [--src FILE]... -o OUT
#
# The interface is made from the RBS alone, with no inference. It holds the
# unit's public classes in the order of their ids, the type of each public
# method, two fingerprints and the Ruby stubs that a unit importing it
# compiles (spinel --use). A method or a module annotated
# `%a{spinel:inline}` is transparent: its source, cut from the --src files,
# goes into the stub whole, and the importer compiles it.
#
# Exit status: 0 written, 1 refused (the message says why), 2 usage.
require "digest"

$decls = []        # [kind, path, super, inline] in the order of the file
$methods = []      # [path, single, name, sig, inline]
$rbs = []
$in_iface = false   # (inside `interface _X`)
$frozen = []       # the classes of %a{spinel:frozen}
$pending_frozen = false
$ivars = []        # [class, @name, type] of a frozen class, in order
$srcs = []

def usage
  $stderr.puts "usage: spinel iface SIG.rbs --base N [--unit NAME] [--src FILE]... -o OUT"
  exit(2)
end

def refuse(msg)
  $stderr.puts "spinel iface: " + msg
  exit(1)
end

# `(Integer, String) -> Item` with single spaces, no leading `::`
def norm_sig(s)
  t = s.strip.gsub(/\s+/, " ").gsub(" ::", " ").gsub("(::", "(").gsub("[::", "[").gsub(",::", ",").gsub("{::", "{")
  t.start_with?("::") ? t[2, t.length - 2] : t
end

# Does sig have `|` outside brackets (an overload or a union return)?
def top_level_bar?(sig)
  depth = 0
  sig.each_char do |ch|
    if ch == "(" || ch == "[" || ch == "{"
      depth += 1
    elsif ch == ")" || ch == "]" || ch == "}"
      depth -= 1
    elsif ch == "|" && depth == 0
      return true
    end
  end
  false
end

def read_rbs(path)
  stack = []
  pending = false
  lineno = 0
  File.read(path).each_line do |raw|
    lineno += 1
    line = raw.chomp.sub(/\A\s*#.*\z/, "").sub(/\s+#.*\z/, "").strip
    next if line.empty?
    if line.start_with?("%a{spinel:frozen}")
      $pending_frozen = true
      line = line.sub("%a{spinel:frozen}", "").strip
      next if line.empty?
    end
    if line.start_with?("%a{spinel:inline}")
      pending = true
      line = line.sub("%a{spinel:inline}", "").strip
      next if line.empty?
    elsif line.start_with?("%a{")
      line = line.sub(/\A%a\{[^}]*\}/, "").strip
      next if line.empty?
    end
    where = path + ":" + lineno.to_s
    if (m = line.match(/\Ainterface\s+(_[A-Z]\w*)\s*\z/))
      # a contract (Spinel::Unit.load checks a loaded unit against it): no class, no stub
      refuse(where + ": an interface inside a class") unless stack.empty?
      $decls << ["interface", m[1], "", false]
      stack << m[1]
      $in_iface = true
      next
    elsif (m = line.match(/\A(class|module)\s+([A-Z][\w:]*)(\s*<\s*([A-Z][\w:]*))?/))
      name = m[2]
      full = stack.empty? || name.start_with?("::") ? name.sub(/\A::/, "") : stack.last + "::" + name
      sup = m[4] ? m[4].sub(/\A::/, "") : ""
      refuse(where + ": a transparent class: only a module can be %a{spinel:inline}") if pending && m[1] == "class"
      refuse(where + ": only a class can be %a{spinel:frozen}") if $pending_frozen && m[1] != "class"
      $frozen << full if $pending_frozen
      $pending_frozen = false
      $decls << [m[1], full, sup, pending]
      stack << full
      pending = false
    elsif line == "end"
      refuse(where + ": `end` with no class") if stack.empty?
      stack.pop
      if $in_iface
        $in_iface = false
        next
      end
    elsif (m = line.match(/\Adef\s+(self\.)?([^:\s]+)\s*:\s*(.*)\z/))
      refuse(where + ": a method outside a class") if stack.empty?
      refuse(where + ": `def self?.` is not supported at a unit boundary") if m[2].start_with?("self?.")
      sig = norm_sig(m[3])
      refuse(where + ": an overload or a union return is not supported at a unit boundary: " + sig) if top_level_bar?(sig)
      $methods << [stack.last, m[1] ? true : false, m[2], sig, pending]
      pending = false
    elsif (m = line.match(/\Aattr_(reader|writer|accessor)\s+(\w+)\s*:\s*(.*)\z/))
      refuse(where + ": an attribute outside a class") if stack.empty?
      t = norm_sig(m[3])
      $methods << [stack.last, false, m[2], "() -> " + t, pending] if m[1] != "writer"
      $methods << [stack.last, false, m[2] + "=", "(" + t + ") -> " + t, pending] if m[1] != "reader"
      pending = false
    elsif (m = line.match(/\A(@\w+)\s*:\s*(.*)\z/)) && !stack.empty? && $frozen.include?(stack.last)
      # the layout of a frozen class: its instance variables in order
      refuse(where + ": an instance variable of a frozen class that may be nil is not supported") if m[2].strip.end_with?("?")
      $ivars << [stack.last, m[1], norm_sig(m[2])]
    elsif line.start_with?("include ") || line.start_with?("extend ") || line.start_with?("@") || line.start_with?("type ")
      # the unit's own detail: not part of the boundary
    else
      refuse(where + ": not understood: " + line)
    end
    $rbs << raw.chomp unless $in_iface
  end
  refuse(path + ": a class is not closed") unless stack.empty?
end

# --- the sources of the transparent items --------------------------------

# The lines of `def NAME` in class path cls, or of `module cls` when name
# is nil, cut from the --src files.
def cut_source(cls, single, name)
  $srcs.each do |path|
    lines = File.read(path).lines
    stack = []
    i = 0
    while i < lines.length
      l = lines[i]
      if (m = l.match(/\A(\s*)(class|module)\s+([A-Z][\w:]*)/))
        full = stack.empty? ? m[3] : stack.last[1] + "::" + m[3]
        if name.nil? && full == cls && m[2] == "module"
          return block_at(lines, i, m[1])
        end
        stack << [m[1], full] unless l.match(/\bend\s*\z/) && l.include?(";")
      elsif (m = l.match(/\A(\s*)end\b/)) && !stack.empty? && stack.last[0] == m[1]
        stack.pop
      elsif !name.nil? && !stack.empty? && stack.last[1] == cls &&
            (m = l.match(/\A(\s*)def\s+(self\.)?([^\s(=;]+)/)) && m[3] == name && (m[2] ? true : false) == single
        return [l] if l.match(/\Adef\s+[^\s(]+(\([^)]*\))?\s*=[^=~]/) || l.strip.match(/\Adef\s+(self\.)?[^\s(]+(\([^)]*\))?\s*=[^=~]/)
        return block_at(lines, i, m[1])
      end
      i += 1
    end
  end
  what = name.nil? ? "module " + cls : cls + (single ? "." : "#") + name
  refuse("the source of the transparent " + what + " is in no --src file")
end

def block_at(lines, i, indent)
  out = [lines[i]]
  j = i + 1
  while j < lines.length
    out << lines[j]
    return out if lines[j].match(/\A#{indent}end\b/)
    j += 1
  end
  refuse("no `end` closes the definition at line " + (i + 1).to_s)
end

# --- the stubs ------------------------------------------------------------

def find_decl(path)
  $decls.each { |d| return d if d[1] == path }
  nil
end

def method_of(path, single, name)
  $methods.each { |m| return m if m[0] == path && m[1] == single && m[2] == name }
  nil
end

# The types of a signature's parameters and its return.
def split_sig(sig)
  refuse("a block crosses a unit boundary only in a transparent method: " + sig) if sig.include?("{")
  m = sig.match(/\A\((.*)\)\s*->\s*(.*)\z/)
  refuse("not a method type: " + sig) unless m
  params = []
  cur = ""
  depth = 0
  m[1].each_char do |ch|
    depth += 1 if ch == "[" || ch == "("
    depth -= 1 if ch == "]" || ch == ")"
    if ch == "," && depth == 0
      params << cur.strip
      cur = ""
    else
      cur += ch
    end
  end
  params << cur.strip unless cur.strip.empty?
  params.each do |p|
    refuse("only required positional parameters cross a unit boundary: " + sig) if p.start_with?("?") || p.start_with?("*") || p.match?(/\A\w+\??:\s/)
  end
  [params, m[2].strip]
end

# A value of type t that the stub answers, so the importer infers the type
# a seed cannot pin (an Array of objects). depth stops a class whose `new`
# takes itself.
def value(t, depth)
  t = t.strip
  t = t[0, t.length - 1] if t.end_with?("?")
  return "0" if t == "Integer"
  return "0.0" if t == "Float"
  return "\"\"" if t == "String"
  return ":a" if t == "Symbol"
  return "true" if t == "bool" || t == "TrueClass" || t == "FalseClass"
  if (m = t.match(/\AArray\[(.*)\]\z/))
    return "[" + value(m[1], depth) + "]"
  end
  if (m = t.match(/\AHash\[(.*)\]\z/))
    kv = split_sig("(" + m[1] + ") -> nil")[0]
    return "{ " + value(kv[0], depth) + " => " + value(kv[1], depth) + " }"
  end
  d = find_decl(t)
  if d && d[0] == "class" && depth < 3
    init = method_of(t, true, "new")
    args = init ? split_sig(init[3])[0].map { |p| value(p, depth + 1) } : []
    return t + ".new(" + args.join(", ") + ")"
  end
  "nil"
end

def stub_method(m)
  params, ret = split_sig(m[3])
  names = []
  params.each_with_index { |_, i| names << "a" + i.to_s }
  head = (m[1] ? "self." : "") + m[2]
  head += "(" + names.join(", ") + ")" unless names.empty?
  "  #: " + m[3] + "\n  def " + head + "\n    " + value(ret, 0) + "\n  end\n"
end

def build_stub
  out = ""
  $decls.each do |d|
    kind, path, sup, inline = d
    if kind == "interface"
      # a class with the contract's methods, never made: a value of a loaded
      # unit's class is typed as this or Object, and a call the stub's arm
      # does not take goes to the unit (sp_unit_send)
      out += "class SpinelContract" + path + "\n"
      $methods.each { |m| out += stub_method(m) if m[0] == path }
      out += "end\nmodule Spinel\n  module Unit\n"
      out += "    def self.load(spinel_unit_path) = spinel_unit_path.empty? ? SpinelContract" + path + " : Object\n"
      out += "  end\nend\n"
      next
    end
    if inline
      out += cut_source(path, false, nil).join
      next
    end
    out += kind + " " + path + (sup.empty? ? "" : " < " + sup) + "\n"
    if $frozen.include?(path)
      # the instance variables, typed and in their order: the importer lays
      # the class out as its owner does (new is the owner's: nothing calls this)
      init = method_of(path, false, "initialize")
      params = init ? split_sig(init[3])[0] : []
      names = []
      params.each_with_index { |_, k| names << "a" + k.to_s }
      out += "  #: " + (init ? init[3] : "() -> void") + "\n  def initialize" + (names.empty? ? "" : "(" + names.join(", ") + ")") + "\n"
      $ivars.each { |v| out += "    " + v[1] + " = " + value(v[2], 0) + "\n" if v[0] == path }
      out += "  end\n"
    end
    $methods.each do |m|
      next unless m[0] == path
      next if m[2] == "initialize" && !m[1]   # (a frozen class's, above)
      if m[4]
        out += "  #: " + m[3] + "\n" + cut_source(path, m[1], m[2]).join
      else
        out += stub_method(m)
      end
    end
    out += "end\n"
  end
  out
end

# --- main ---------------------------------------------------------------

sig_path = nil
out_path = nil
unit = nil
base = -1
i = 0
while i < ARGV.length
  a = ARGV[i]
  if a == "-o"
    out_path = ARGV[i + 1]
    i += 2
  elsif a == "--base"
    base = ARGV[i + 1].to_i
    i += 2
  elsif a == "--unit"
    unit = ARGV[i + 1]
    i += 2
  elsif a == "--src"
    $srcs << ARGV[i + 1]
    i += 2
  elsif a.start_with?("-")
    usage
  else
    sig_path = a
    i += 1
  end
end
usage if sig_path.nil? || out_path.nil? || base < 0
unit = File.basename(sig_path).sub(/\..*\z/, "") if unit.nil?
refuse("--unit " + unit + ": the name must be a C identifier") unless unit.match(/\A[A-Za-z_]\w*\z/)
read_rbs(sig_path)

# `initialize` is called through `new`, a singleton method of the class
$methods.each_with_index do |m, k|
  # (a frozen class keeps it: an importer's subclass calls it with super)
  next unless m[2] == "initialize" && !m[1] && !$frozen.include?(m[0])
  params = split_sig(m[3])[0]
  $methods[k] = [m[0], true, "new", "(" + params.join(", ") + ") -> " + m[0], m[4]]
end

# The interface fingerprint: the classes in their order (it is the order of
# their ids) and every method type, sorted. The inline fingerprint: the
# sources of the transparent items.
lines = []
$decls.each { |d| lines << d[0] + " " + d[1] + (d[2].empty? ? "" : " < " + d[2]) + (d[3] ? " inline" : "") + ($frozen.include?(d[1]) ? " frozen" : "") }
$ivars.each { |v| lines << "ivar " + v[0] + " " + v[1] + " " + v[2] }
ms = []
$methods.each { |m| ms << m[0] + (m[1] ? "." : "#") + m[2] + " " + m[3] + (m[4] ? " inline" : "") }
ms.sort.each { |l| lines << l }
fp = Digest::SHA256.hexdigest(lines.join("\n"))
stub = build_stub
inl = ""
$decls.each { |d| inl += cut_source(d[1], false, nil).join if d[3] }
contract = $decls.all? { |d| d[0] == "interface" }
$methods.each { |m| inl += cut_source(m[0], m[1], m[2]).join if m[4] }
ifp = Digest::SHA256.hexdigest(inl)

out = "# spinel-iface 1\n# unit " + unit + "\n# base " + base.to_s + "\n"
out += "# fingerprint " + fp + "\n# inline-fingerprint " + ifp + "\n"
out += "# contract\n" if contract
$frozen.each { |f| out += "# frozen " + f + "\n" }
$ivars.each { |v| out += "# ivar " + v[0] + " " + v[1] + " " + v[2] + "\n" }
$decls.each { |d| out += "# " + d[0] + " " + d[1] + (d[2].empty? ? "" : " < " + d[2]) + "\n" }
$methods.each { |m| out += "# " + (m[4] ? "inline" : "def") + " " + m[0] + (m[1] ? "." : "#") + m[2] + " " + m[3] + "\n" }
$rbs.each { |l| out += "#rbs " + l + "\n" }
out += "# stub\n" + stub
File.write(out_path, out)
