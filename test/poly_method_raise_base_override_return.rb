# A base class method that only raises used to get a C `void` return type.
# If a subclass overrides it with a value-returning method, a call compiled in
# the base context must not emit `sp_RbVal = <void call>`.

module Helper
  def self.find(t)
    t.to_s
  end
end

class Base
  def self.table_name
    raise "abstract"
  end

  def self.lookup
    Helper.find(table_name)
  end
end

class Article < Base
  def self.table_name
    "articles"
  end

  def self.lookup
    0
  end
end

puts Article.lookup
