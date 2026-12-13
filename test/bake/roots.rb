# Two values loaded from their Marshal bytes, under the GC's checks
# (make bake-test runs each test with SPINEL_GC_VERIFY=1
# SPINEL_GC_STRESS=2 as well): the bytes the load reads must be a String
# the collector can mark.
require_relative "lib/roots"

GC.start
p Roots::MIXED, Roots::INTS
