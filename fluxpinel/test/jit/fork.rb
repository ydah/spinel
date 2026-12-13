# a child of fork records its own calls only
def hot(x) = x + 1
1000.times { hot(1) }
pid = fork { def kid(x) = x * 2; 10.times { kid(1) } }
Process.wait(pid)
