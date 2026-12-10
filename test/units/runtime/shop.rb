class Point
  def initialize(n)
    @n = n
  end

  def n = @n
end

module Shop
  def self.guard(pr)
    pr.call
    "no raise"
  rescue StandardError => e
    "rescued #{e.class}: #{e.message}"
  end

  def self.same(s) = s.equal?(:shared)
  def self.show(o) = o.to_s
  def self.point(n) = Point.new(n)
end

$shop_keep = ["shop", "global"]

module Shop
  def self.catcher(pr) = catch(:done) { pr.call; 0 }
  def self.apply(pr) = pr.call("shop")
  def self.keep
    GC.start
    $shop_keep.join(" ")
  end
end
