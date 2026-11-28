#!/bin/sh
# Launch probe (added 2026-11-27, not part of YouTube): only records that the TV started it, as whom
# and with what permissions. Remove this file and the "Launch Probe" tile to undo.
{
echo "probe started: $(date)"
echo "arguments: $*"
echo "security label: $(cat /proc/self/attr/current)"
grep -E '^(Uid|Gid|Groups|CapEff|PPid|Seccomp):' /proc/self/status
read -r parent < /proc/$PPID/comm && echo "started by: $parent"
echo "library path: $LD_LIBRARY_PATH"
for f in /dev/fusion0 /dev/fb0 /dev/mali0 /dev/input/event10 /dev/input/event11 /dev/snd/pcmC0D7p; do
  if [ -r $f ] && [ -w $f ]; then echo "$f: readable and writable"; elif [ -e $f ]; then echo "$f: present, no access by file permissions"; else echo "$f: absent"; fi
done
} >> /tmp/psx_launch_probe.log 2>&1
exit 0
