# SIGTERM raises SignalException in the main thread of a program of
# units, as in a whole program. run.sh sends it once the file is there.
File.write("ready", "")
begin
  sleep 10
rescue SignalException => e
  p [e.class, e.signo]
end
