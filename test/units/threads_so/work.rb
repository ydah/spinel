# A unit loaded at run time, called while the thread of unit bg runs.
module Work
  def self.par(n)
    ts = []
    n.times { |i| ts << Thread.new(i) { |k| (1..1000).sum * k } }
    ts.sum(&:value)
  end

  def self.text(n)
    a = []
    n.times { |i| a << "w#{i}" * 3 }
    GC.start
    a.join(",").size
  end
end
