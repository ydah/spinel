# A class whose layout its interface gives (geo.rbs): app subclasses it.
class Item
  def initialize(name, price)
    @name = name
    @price = price
  end
  def name = @name
  def price = @price
  def label = @name + ":" + @price.to_s
end
p Item.new("a", 1).label
