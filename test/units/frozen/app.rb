# A subclass of a frozen class of unit geo, which reads its fields.
class Special < Item
  def initialize(name)
    super(name, 5)
    @tag = "sale"
  end
  def describe = @tag + " " + @name + " " + (@price * 2).to_s
  def bump
    @price += 1
    self
  end
end
s = Special.new("pen")
puts s.describe
puts s.label
p s.price
puts s.bump.label
i = Item.new("cup", 3)
puts i.label
p s.is_a?(Item)
p [s, i].map(&:price)
