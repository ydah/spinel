module Defaults
  def self.counts
    h = Hash.new(0)
    %w[a b a].each { |w| h[w] += 1 }
    h
  end

  def self.names
    h = Hash.new("?")
    h["a"] = "x"
    h
  end

  def self.squares
    h = Hash.new(-1)
    [1, 2, 3].each { |i| h[i] = i * i }
    h
  end

  def self.words
    h = Hash.new("none")
    h[1] = "one"
    h
  end

  # spinel: bake
  COUNTS = counts
  # spinel: bake
  FROZEN = counts.freeze
  # spinel: bake
  NAMES = names
  # spinel: bake
  SQUARES = squares
  # spinel: bake
  WORDS = words
end
