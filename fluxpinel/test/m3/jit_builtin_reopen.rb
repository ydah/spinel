# A module prepended to a builtin class, and a def in the singleton class
# of a builtin object, change what a call of the method does: a native
# variant that calls the method in C runs no more (make test-jit, docs/jit.md)

def m(x) = x * 2
def up(s) = s.upcase
p m(3), up("a")

t = +"b"
def t.upcase = :singleton
p up(t), up("c")

module Twice
  def *(o) = 99
end
Integer.prepend(Twice)
p m(3)
