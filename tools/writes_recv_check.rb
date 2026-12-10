# Checks BOPF_WRITES_RECV in src/builtin_ops.c against the mutator name
# predicates of src/builtin_names.c: every String or Array row of a name
# the predicates call a mutator carries the flag, and so does every bang.
# Usage: ruby tools/writes_recv_check.rb
names = File.read(File.expand_path("../src/builtin_names.c", __dir__))
list = ->(tag) { names[/BN_ADD\(#{tag}, ([^;]*)\);/, 1].scan(/"([^"]+)"/).flatten }
streq = ->(fn) { names[/^int #{fn}\(const char \*n\) \{\n(.*?)\n\}/m, 1].scan(/sp_streq\(n, "([^"]+)"\)/).flatten }
want = {
  "TY_STRING" => list.("BN_STR_REASSIGN_MUTATOR") + list.("BN_STRING_POSITION_MUTATOR") +
                 streq.("is_string_byte_mutator") + streq.("is_encoding_mutator"),
  "BOP_ANY_ARRAY" => streq.("is_array_self_mutator0"),
}
missing = []
rows = 0
ops = File.read(File.expand_path("../src/builtin_ops.c", __dir__))
table = ops[/^static const BuiltinOp bop_rows\[\] = \{\n(.*?)^\};/m, 1]
# one entry per row, a row's continuation lines joined to it
table.split(/\n(?=  [{\/])/).each do |l|
  m = l.match(/\A  \{ (TY_STRING|BOP_ANY_ARRAY|BOP_ANY_HASH), *"([^"]+)",/) or next
  recv, name = m[1], m[2]
  next unless (want[recv] || []).include?(name) || name.end_with?("!")
  rows += 1
  missing << "#{recv} #{name}" unless l.include?("BOPF_WRITES_RECV")
end
missing.uniq.each { |x| puts "missing BOPF_WRITES_RECV: #{x}" }
puts "writes-recv-check: #{rows} rows checked, #{missing.size} missing"
exit(missing.empty? ? 0 : 1)
