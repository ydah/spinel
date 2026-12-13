# With FLUXPINEL_JIT_HOT=2000: the parent calls step 1999 times, and the
# child of fork counts on from there, so its first call makes step hot
def step(j) = j * 2 + 1
1999.times { |i| step(i) }
pid = fork { 1100.times { |i| step(i) } }
Process.wait(pid)
