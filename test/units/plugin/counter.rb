class Counter
  def initialize
    @runs = []
  end
  def title = "counter " + @runs.size.to_s
  def run(n)
    @runs << n
    (1..n).sum
  end
end
