# A unit with Array and Hash values, linked with a root and a host that
# have none: inspect and JSON need the hooks the unit installs.
module Cart
  def self.show
    p [1, 2, 3]
    p({ a: 1 })
    p [[1, "x"], nil]
  end
end
