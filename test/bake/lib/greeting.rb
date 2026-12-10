module Greeting
  # spinel: bake
  TEXT = ENV.fetch("BAKE_GREETING", "none").freeze
end
