# Loads each plugin named on the command line and runs it.
ARGV.each do |path|
  begin
    k = Spinel::Unit.load(path)
    o = k.new
    puts o.title
    p o.run(3)
    p Spinel::Unit.load(path) == k
  rescue LoadError => e
    puts "LoadError: " + e.message.sub(/\A.*\//, "")
  end
end
