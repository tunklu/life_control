#!/bin/sh
# Keep all 4 CPU cores online and limit frequency by temperature.
LOG=/var/log/hub-monitor.log
ONLINE=/sys/devices/system/cpu
D=/sys/devices/system/cpu/cpu0/cpufreq
max_temp() {
  m=0
  for z in /sys/class/thermal/thermal_zone*/temp; do
    t=$(cat "$z" 2>/dev/null)
    case "$t" in ''|*[!0-9-]*) continue;; esac
    [ "$t" -lt 0 ] && continue
    [ "$t" -gt 120000 ] && continue
    [ "$t" -gt "$m" ] && m=$t
  done
  echo "$m"
}
enable_cores() {
  for c in 1 2 3; do
    [ -e "$ONLINE/cpu$c/online" ] && echo 1 > "$ONLINE/cpu$c/online"
  done
}
set_max() {
  [ -w "$D/scaling_max_freq" ] && echo "$1" > "$D/scaling_max_freq" 2>/dev/null
}
case "$1" in
  start)
    mkdir -p /var/log
    [ -e "$D/scaling_governor" ] && echo interactive > "$D/scaling_governor" 2>/dev/null
    # Disable kernel HPS hotplug: it turns cores off on idle.
    [ -w /proc/hps/enabled ] && echo 0 > /proc/hps/enabled
    enable_cores
    (
      while true; do
        t=$(max_temp)
        enable_cores
        if [ "$t" -ge 85000 ]; then
          set_max 702000
          pol=low
        elif [ "$t" -ge 75000 ]; then
          set_max 936000
          pol=mid
        else
          set_max 1287000
          pol=full
        fi
        echo "$(date '+%F %T') temp_max_mC=$t cores=$(cat $ONLINE/online) freq=$(cat $D/scaling_cur_freq 2>/dev/null) max=$(cat $D/scaling_max_freq 2>/dev/null) policy=$pol" >> "$LOG"
        sleep 10
      done
    ) &
    echo $! > /run/cpu_thermal.pid
    ;;
  stop)
    [ -f /run/cpu_thermal.pid ] && kill $(cat /run/cpu_thermal.pid) 2>/dev/null
    rm -f /run/cpu_thermal.pid
    ;;
  status)
    echo "cores: $(cat $ONLINE/online)"
    echo "temp_max_mC: $(max_temp)"
    cat "$LOG" 2>/dev/null | tail -5
    ;;
esac
