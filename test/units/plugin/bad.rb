class Bad
  def title = "bad"
  def run(s) = s.size
end
p Bad.new.run("ab")
