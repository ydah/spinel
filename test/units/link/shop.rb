module Shop
  def self.run
    c = Cart.new
    c.add(Item.new("pen", 3)).add(Item.make(4))
    puts c.total
    puts c.items.map(&:name).join(",")
    puts c.items[0].with_tax(0.5)
    xs = [1, 2, 3]
    c.scale!(xs)
    p xs
    it = c.items.first
    puts it.price + 10
    p c.items.map(&:cheap?)
  end
end
