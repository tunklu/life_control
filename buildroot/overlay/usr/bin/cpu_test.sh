#!/bin/sh
# Load test: all 4 cores busy for 60 s, log temperature every 5 s.
ONLINE=/sys/devices/system/cpu
for c in 1 2 3; do echo 1 > "$ONLINE/cpu$c/online" 2>/dev/null; done
echo "start cores=$(cat $ONLINE/online)"
pids=""
for i in 1 2 3 4; do yes > /dev/null & pids="$pids $!"; done
i=0
while [ $i -lt 12 ]; do
  m=0
  for z in /sys/class/thermal/thermal_zone*/temp; do
    t=$(cat "$z" 2>/dev/null)
    case "$t" in ''|*[!0-9-]*) continue;; esac
    [ "$t" -lt 0 ] && continue; [ "$t" -gt 120000 ] && continue
    [ "$t" -gt "$m" ] && m=$t
  done
  echo "$(date '+%T') temp_max_mC=$m freq=$(cat $ONLINE/cpu0/cpufreq/scaling_cur_freq 2>/dev/null) cores=$(cat $ONLINE/online)"
  sleep 5
  i=$((i+1))
done
kill $pids 2>/dev/null
echo "stop"
