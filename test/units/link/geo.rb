class Item
  def initialize(name, price)
    @name = name
    @price = price
  end

  def name = @name
  def price = @price
  def with_tax(rate) = @price * (1.0 + rate)
  def cheap? = price < 4
  def self.make(n) = new("made", n)
end

class Cart
  def initialize
    @items = []
  end

  def add(item)
    @items << item
    self
  end

  def size = @items.size
  def total = @items.sum { |i| i.price }
  def items = @items

  def scale!(xs)
    xs.map! { |x| x * 2 }
    xs
  end
end
