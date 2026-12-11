# A7.4: another assignment that widens a baked constant is refused.
require_relative "lib/err_wider"
ErrWider::INTS = ["a"]
p ErrWider::INTS
