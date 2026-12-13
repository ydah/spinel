# spinel link -- link the units of a program (docs/units.md).
#
#   spinel link A.unit.json B.unit.json ... -o app [--lto] [--cc CC]
#   spinel link --plan units.plan -o app [--lto] [--cc CC]
#   ... --dynamic: the program can load units (Spinel::Unit.load): it links
#   the whole runtime and exports its symbols
#
# The first form checks the manifests that `spinel --unit` wrote and links
# the units (the C beside each manifest) into one program. It stops when a
# unit was compiled against an interface its owner no longer has, when two
# units were built by different compilers or with another Integer, when
# the units import each other in a cycle, when their class ids meet, or
# when the two sides of an imported method lay its values out differently.
# It makes the root kernel and a `main` that runs the units' top levels in
# the order of their imports.
#
# The second form builds the units first. A line of the plan is
#   unit NAME FILE BASE [iface=SIG.rbs] [use=A,B] [src=F,G]
# A unit is compiled again only when its sources (src=, else FILE) or an
# interface it imports changed: a unit whose imported interfaces kept their
# fingerprints is not inferred again. Its C is compiled again only when it
# changed. The build lives in APP.units/.
#
# Exit status: 0 linked, 1 refused or failed (the message says why), 2 usage.
require "digest"
require_relative "tool_common"

$spinel = ""
$lib = ""
$cc = "cc"
$lto = false
$dynamic = false

def usage
  $stderr.puts "usage: spinel link A.unit.json ... -o APP [--lto] [--dynamic] [--cc CC]"
  $stderr.puts "       spinel link --plan FILE -o APP [--lto] [--dynamic] [--cc CC]"
  exit(2)
end

def refuse(msg)
  $stderr.puts "spinel link: " + msg
  exit(1)
end

def run(cmd)
  out = sh(cmd)
  refuse("failed: " + cmd + "\n" + out) unless $sh_status == 0
  out
end

# --- manifests --------------------------------------------------------------

def jstr(text, key)
  m = text.match(/"#{key}": "((?:[^"\\]|\\.)*)"/)
  m ? m[1].gsub("\\t", "\t").gsub("\\\"", "\"").gsub("\\\\", "\\") : ""
end

def jint(text, key)
  m = text.match(/"#{key}": (-?\d+)/)
  m ? m[1].to_i : -1
end

# [name, base, ncls, fp, ifp, abi, imports [[unit, fp, ifp]], ctypes {key => c}, c path]
def read_manifest(path)
  refuse(path + ": no such manifest") unless File.exist?(path)
  t = File.read(path)
  imports = []
  t.scan(/\{"unit": "([^"]*)", "fingerprint": "([^"]*)", "inline_fingerprint": "([^"]*)"\}/) do |u, f, i|
    imports << [u, f, i]
  end
  ctypes = {}
  cpart = t.split("\"ctypes\": [")[1] || ""
  cpart.scan(/"((?:[^"\\]|\\.)*)"/) do |m|
    line = m[0].gsub("\\t", "\t")
    k, v = line.split("\t", 2)
    ctypes[k] = v
  end
  c = path.sub(/\.unit\.json\z/, ".c")
  refuse(path + ": the C of the unit, " + c + ", is missing") unless File.exist?(c)
  [jstr(t, "unit"), jint(t, "base"), jint(t, "ncls"), jstr(t, "fingerprint"),
   jstr(t, "inline_fingerprint"), jstr(t, "abi"), imports, ctypes, c]
end

# The slots of `ret(p1, p2)`: the return, then the parameters.
def slots(t)
  i = t.index("(")
  [t[0, i]] + t[i + 1, t.length - i - 2].split(", ")
end

# Values cross a unit boxed, so a slot one side keeps boxed (sp_RbVal)
# takes what the other sends, and a void return answers no value. Two
# unboxed layouts must be the same. ponytail: a nil sent where the other
# side holds a plain Integer raises there, not here.
def same_layout(a, b)
  sa = slots(a)
  sb = slots(b)
  return false if sa.length != sb.length
  sa.each_with_index do |x, i|
    y = sb[i]
    next if x == y || x == "sp_RbVal" || y == "sp_RbVal"
    # an Integer or Float that may be nil boxes as the plain one does
    next if x.sub("sp_o", "sp_") == y.sub("sp_o", "sp_") && (x == "sp_oint" || y == "sp_oint" || x == "sp_ofloat" || y == "sp_ofloat")
    next if i == 0 && (x == "void" || y == "void" || x == "" || y == "")
    return false
  end
  true
end

def check(units)
  by = {}
  units.each { |u| by[u[0]] = u }
  units.each do |u|
    refuse("units " + units[0][0] + " and " + u[0] + " were built differently (" + units[0][5] + " / " + u[5] + "); build them again with one compiler and the same options") if u[5] != units[0][5]
    u[6].each do |imp|
      o = by[imp[0]]
      refuse("unit " + u[0] + " imports unit " + imp[0] + ", which is not linked") if o.nil?
      if o[3] != imp[1] || o[4] != imp[2]
        what = o[3] != imp[1] ? "interface" : "transparent items"
        refuse("units " + u[0] + " and " + o[0] + " make inconsistent assumptions over the " + what +
               " of " + o[0] + ": " + u[0] + " was compiled against " + (o[3] != imp[1] ? imp[1] : imp[2])[0, 12] +
               ", " + o[0] + " has " + (o[3] != imp[1] ? o[3] : o[4])[0, 12] + "; compile " + u[0] + " again")
      end
    end
    u[7].each do |k, v|
      owner = by[k.split(":")[0]]
      next if owner.nil? || owner[0] == u[0]
      if k.end_with?("@typed")
        # a typed call (UNIT_t_K): one C signature on both sides
        ov = owner[7][k.sub("@typed", "")]
        next if ov == v
        refuse("units " + u[0] + " and " + owner[0] + " give " + k.split(":", 2)[1].sub("@typed", "") + " other C types (" + v + " / " + ov.to_s +
               "), and " + u[0] + " calls it directly; write its types so that both sides agree")
      end
      ov = owner[7][k]
      next if ov.nil?   # a transparent method: compiled on this side
      if k.end_with?("@layout")
        next if v == ov
        refuse("units " + u[0] + " and " + owner[0] + " lay out the fields of the frozen class " + k.split(":", 2)[1].sub("@layout", "") +
               " differently (" + v + " / " + ov + "); give its instance variables the types the owner infers")
      end
      refuse("units " + u[0] + " and " + owner[0] + " lay out " + k.split(":", 2)[1] + " differently (" + v + " / " + ov + "); write its types so that both sides agree") unless same_layout(v, ov)
    end
    units.each do |o|
      next if o[0] == u[0] || !(u[1] < o[2] && o[1] < u[2])
      refuse("the class ids of units " + u[0] + " (" + u[1].to_s + ".." + (u[2] - 1).to_s + ") and " + o[0] +
             " (" + o[1].to_s + ".." + (o[2] - 1).to_s + ") meet; compile one with another --unit-base")
    end
  end
  # the order of the imports: an imported unit's top level runs first
  order = []
  state = {}
  visit = lambda do |n, path|
    refuse("the units import each other in a cycle: " + (path + [n]).join(" -> ")) if state[n] == 1
    next if state[n] == 2
    state[n] = 1
    by[n][6].each { |imp| visit.call(imp[0], path + [n]) }
    state[n] = 2
    order << by[n]
  end
  units.each { |u| visit.call(u[0], []) }
  order
end

# --- the link -----------------------------------------------------------

def compile_c(c, o)
  flags = " -O2 -w -I" + shell_word($lib) + ($lto ? " -flto" : "") + ($mt ? " -DSP_THREADS" : "")
  stamp = Digest::SHA256.hexdigest(File.read(c) + flags)
  return false if File.exist?(o) && File.exist?(o + ".sha") && File.read(o + ".sha") == stamp
  run($cc + flags + " -c " + shell_word(c) + " -o " + shell_word(o))
  File.write(o + ".sha", stamp)
  true
end

def link(order, app, dir)
  Dir.mkdir(dir) unless File.directory?(dir)
  # A unit that uses threads makes the whole program threaded.
  $mt = order.any? { |u| File.read(u[8]).include?("/* SPINEL_USES_THREADS */") }
  root = dir + "/link-root"   # (a unit name is an identifier: no clash)
  # (keyed on the compiler, as a unit is: the root defines part of the host's interface)
  unless File.exist?(root + ".c") && File.exist?(root + ".key") && File.read(root + ".key") == $spinel_rev
    File.write(root + ".rb", "# the root kernel of the units\n")
    run(shell_word($spinel) + " " + shell_word(root + ".rb") + " -c --no-line-map --ext-init root_init --unit-root -o " + shell_word(root + ".c"))
    File.write(root + ".key", $spinel_rev)
  end
  main = "/* Generated by spinel link: the units' top levels in the order of their imports. */\n"
  main += "void root_init(void);\nvoid sp_unit_args(int argc, char **argv);\nint sp_unit_main_end(void);\nvoid sp_unit_main_begin(void);\n"
  order.each { |u| main += "void " + u[0] + "_init(void);\n" }
  main += "int main(int argc, char **argv) {\n  root_init();\n  sp_unit_args(argc, argv);\n  sp_unit_main_begin();\n"
  order.each { |u| main += "  " + u[0] + "_init();\n" }
  main += "  return sp_unit_main_end();\n}\n"
  File.write(dir + "/link-main.c", main) unless File.exist?(dir + "/link-main.c") && File.read(dir + "/link-main.c") == main
  objs = []
  compile_c(root + ".c", root + ".o")
  compile_c(dir + "/link-main.c", dir + "/link-main.o")
  objs << root + ".o" << dir + "/link-main.o"
  order.each do |u|
    o = dir + "/" + u[0] + ".o"
    compile_c(u[8], o)
    objs << o
  end
  mt = $mt ? "_mt" : ""
  rt = shell_word($lib + "/libspinel_rt" + mt + ".a")
  os = sh("uname -s").strip
  darwin = os == "Darwin"
  if $dynamic
    whole = $lib + "/libspinel_rt" + mt + "_unithost.a"
    refuse(whole + " is missing; make runtime-unithost") unless File.exist?(whole)
    rt = darwin ? "-Wl,-export_dynamic -Wl,-force_load," + shell_word(whole) :
         "-rdynamic -Wl,--whole-archive " + shell_word(whole) + " -Wl,--no-whole-archive -ldl"
  end
  # String#crypt is libcrypt's crypt(3) off Darwin and OpenBSD, as the driver
  # links it (add_host_libs); the whole archive always has it
  rt += " -lcrypt" if !darwin && os != "OpenBSD" && ($dynamic || order.any? { |u| File.read(u[8]).include?("sp_str_crypt(") })
  run($cc + ($lto ? " -flto -O2" : "") + " " + objs.map { |x| shell_word(x) }.join(" ") + " " + rt + " -lm -lpthread -o " + shell_word(app))
end

# --- the plan -----------------------------------------------------------

def iface_fp(path)
  File.read(path).each_line do |l|
    return l.strip.sub("# fingerprint ", "") if l.start_with?("# fingerprint ")
  end
  ""
end

def iface_ifp(path)
  File.read(path).each_line do |l|
    return l.strip.sub("# inline-fingerprint ", "") if l.start_with?("# inline-fingerprint ")
  end
  ""
end

def build(plan, dir)
  Dir.mkdir(dir) unless File.directory?(dir)
  base_dir = dir_name(plan)
  manifests = []
  File.read(plan).each_line do |line|
    w = line.strip.split(/\s+/)
    next if w.empty? || w[0].start_with?("#")
    refuse(plan + ": not a unit line: " + line.strip) unless w[0] == "unit" && w.length >= 4
    name = w[1]
    file = base_dir + "/" + w[2]
    base = w[3]
    iface = ""
    uses = []
    srcs = [file]
    w[4, w.length - 4].each do |opt|
      if opt.start_with?("iface=")
        iface = base_dir + "/" + opt.sub("iface=", "")
      elsif opt.start_with?("use=")
        uses = opt.sub("use=", "").split(",")
      elsif opt.start_with?("src=")
        srcs = opt.sub("src=", "").split(",").map { |s| base_dir + "/" + s }
      else
        refuse(plan + ": unknown option " + opt)
      end
    end
    flags = " --unit " + name + " --unit-base " + base + " --ext-class all"
    key = ""
    srcs.each { |s| key += Digest::SHA256.hexdigest(File.read(s)) }
    out = dir + "/" + name
    if iface != ""
      # the interface: from the RBS alone, no inference
      args = " --unit " + name + " --base " + base
      srcs.each { |s| args += " --src " + shell_word(s) }
      run(shell_word($spinel) + " iface " + shell_word(iface) + args + " -o " + shell_word(out + ".iface"))
      flags += " --iface " + shell_word(out + ".iface")
      key += Digest::SHA256.hexdigest(File.read(out + ".iface"))
    end
    uses.each do |u|
      f = dir + "/" + u + ".iface"
      refuse(plan + ": unit " + name + " uses " + u + ", which has no interface above it") unless File.exist?(f)
      flags += " --use " + shell_word(f)
      key += iface_fp(f) + iface_ifp(f)
    end
    key = Digest::SHA256.hexdigest(key + $spinel_rev)
    if File.exist?(out + ".c") && File.exist?(out + ".unit.json") && File.exist?(out + ".key") && File.read(out + ".key") == key
      $stderr.puts "unit " + name + ": up to date"
    else
      $stderr.puts "unit " + name + ": compile"
      run(shell_word($spinel) + " " + shell_word(file) + " -c --no-line-map" + flags + " -o " + shell_word(out + ".c"))
      File.write(out + ".key", key)
    end
    manifests << out + ".unit.json"
  end
  manifests
end

# --- main ---------------------------------------------------------------

app = ""
plan = ""
files = []
i = 0
while i < ARGV.length
  a = ARGV[i]
  if a == "-o"
    app = ARGV[i + 1].to_s
    i += 2
  elsif a == "--plan"
    plan = ARGV[i + 1].to_s
    i += 2
  elsif a == "--cc"
    $cc = ARGV[i + 1].to_s
    i += 2
  elsif a == "--lto"
    $lto = true
    i += 1
  elsif a == "--dynamic"
    $dynamic = true
    i += 1
  elsif a.start_with?("-")
    usage
  else
    files << a
    i += 1
  end
end
usage if app == "" || (plan == "" && files.empty?)
$spinel = find_spinel(1)
$lib = dir_name($spinel) + "/../lib"
$lib = dir_name($spinel) + "/lib" unless File.exist?($lib + "/spinel_rt.h")
$spinel_rev = sh(shell_word($spinel) + " --version").strip
dir = app + ".units"
files = build(plan, dir) if plan != ""
order = check(files.map { |f| read_manifest(f) })
link(order, app, dir)
