module Table
  def self.load(path)
    File.readlines(path, chomp: true).map(&:to_i)
  end

  ROWS = load(File.join(__dir__, "../data/rows.txt")) * 40000
end
