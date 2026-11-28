#!/system/bin/sh
D=/data/local/shenyu
i=0
while [ "$(getprop sys.boot_completed)" != "1" ] && [ $i -lt 120 ]; do sleep 1; i=$((i+1)); done
sleep 5
cd "$D" || exit 0
[ -x ./shenyu_elf ] || exit 0
pkill -f shenyu_elf 2>/dev/null
sleep 1
setsid ./shenyu_elf >> "$D/out.log" 2>&1 &
sleep 2
if ! pgrep -f shenyu_elf > /dev/null 2>&1; then
  sleep 5
  setsid ./shenyu_elf >> "$D/out.log" 2>&1 &
fi