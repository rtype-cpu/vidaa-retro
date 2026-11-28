#!/bin/sh
# tvcheck.sh: does this TV look able to run the programs of vidaa-retro?
#
# Run it on the TV, as root, over SSH:      sh tvcheck.sh
# It only reads things; it changes nothing and shows nothing on the screen.
# It needs nothing beyond sh, cat, ls, grep, sed and awk.
#
# Each line starts with  ok    : the same as on the TV everything was built and tested on
#                        DIFF  : different; it may still work, or need a rebuild or changes
#                        STOP  : the ready-built programs cannot run here as they are
# The last lines give the verdict and what to try next.

stops=0
diffs=0
ok()   { echo "ok    $1"; }
diff_() { echo "DIFF  $1"; diffs=$((diffs + 1)); }
stop() { echo "STOP  $1"; stops=$((stops + 1)); }
info() { echo "      $1"; }

echo "vidaa-retro compatibility check (reads only, shows nothing on screen)"
echo

# ---- who is running this -------------------------------------------------------------------------
# (some TVs have no `id` command; only root can read another program's environment)
if [ "$(id -u 2>/dev/null)" = "0" ] || [ -r /proc/1/environ ]; then ok "running as root"; else stop "not running as root: the programs need root (see REQUIREMENTS.md)"; fi

# ---- processor -----------------------------------------------------------------------------------
cores=$(grep -c "^processor" /proc/cpuinfo 2>/dev/null)
part=$(grep -m1 "CPU part" /proc/cpuinfo 2>/dev/null | sed 's/.*: *//')
feat=$(grep -m1 -i "^Features" /proc/cpuinfo 2>/dev/null)
case "$part" in
  0xd09) name="Cortex-A73" ;;
  0xd03) name="Cortex-A53" ;;
  0xd04) name="Cortex-A35" ;;
  0xd05) name="Cortex-A55" ;;
  0xd07) name="Cortex-A57" ;;
  0xd08) name="Cortex-A72" ;;
  0xd0a) name="Cortex-A75" ;;
  0xd0b) name="Cortex-A76" ;;
  0xd0d) name="Cortex-A77" ;;
  0xc07) name="Cortex-A7" ;;
  0xc09) name="Cortex-A9" ;;
  0xc0f) name="Cortex-A15" ;;
  "")    name="unknown" ;;
  *)     name="ARM part $part" ;;
esac
if [ "$part" = "0xd09" ]; then ok "processor: $cores x $name"
else
  case "$part" in
    0xd03|0xd04|0xd05|0xc07|0xc09) diff_ "processor: $cores x $name: a slower core than the test TV's Cortex-A73; the lighter systems may run, the heavier ones (Dreamcast, GZDoom, PlayStation at 4K) probably not at full speed" ;;
    "") stop "processor: could not read /proc/cpuinfo, or this is not an ARM processor" ;;
    *) diff_ "processor: $cores x $name (test TV: 4 x Cortex-A73). The ready-built programs are tuned for the A73 but use only ordinary ARMv8 instructions" ;;
  esac
fi
if [ "${cores:-0}" -lt 4 ] 2>/dev/null; then diff_ "only $cores processor cores (test TV: 4): Doom's faster screen wipe, PlayStation's threaded drawing and Flycast want several"; fi
case "$feat" in
  *neon*|*asimd*) ok "NEON (fast arithmetic) present" ;;
  *) stop "no NEON in the processor's feature list: the emulators' fast paths need it" ;;
esac
speed=$(cat /sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq 2>/dev/null)
if [ -n "$speed" ]; then
  mhz=$((speed / 1000))
  if [ "$mhz" -ge 1700 ]; then ok "processor speed up to $mhz MHz"; else diff_ "processor speed up to $mhz MHz (test TV: 1800)"; fi
else info "processor speed: not reported"; fi

# ---- kernel and the kind of programs it runs -----------------------------------------------------
kernel=$(cat /proc/version 2>/dev/null | sed 's/ (.*//')
arch=$(uname -m 2>/dev/null)
info "kernel: $kernel${arch:+, $arch}"
if [ -e /lib/ld-linux-armhf.so.3 ]; then ok "32-bit ARM hard-float programs can start here (/lib/ld-linux-armhf.so.3)"
elif [ -e /lib/ld-linux.so.3 ]; then stop "this system runs 32-bit ARM soft-float programs: everything would have to be rebuilt for it"
elif [ -e /lib/ld-linux-aarch64.so.1 ] || [ -e /lib64/ld-linux-aarch64.so.1 ]; then stop "this system runs 64-bit ARM programs only: everything would have to be rebuilt as 64-bit"
elif ls /lib/ld-musl-* >/dev/null 2>&1; then stop "this system uses the musl C library, not glibc: everything would have to be rebuilt"
else stop "no ARM program loader found in /lib: not the kind of system these programs were built for"; fi

libc=$(ls /lib/libc-2.*.so 2>/dev/null | sed 's/.*libc-//; s/\.so//' | awk 'NR==1')
if [ -n "$libc" ]; then
  minor=$(echo "$libc" | sed 's/^2\.//; s/[^0-9].*//')
  if [ "${minor:-0}" -ge 31 ] 2>/dev/null; then ok "C library: glibc $libc (2.31 or newer is needed)"
  else stop "C library: glibc $libc is older than the 2.31 the programs were built for: they need rebuilding for it"; fi
elif [ -e /lib/libc.so.6 ]; then diff_ "C library: glibc present, version not readable from the file name (2.31 or newer is needed)"
else stop "C library: no glibc found in /lib"; fi

# ---- the TV's libraries --------------------------------------------------------------------------
pid=$(grep -l "^SystemUI" /proc/[0-9]*/comm 2>/dev/null | awk 'NR==1' | sed 's#/proc/##; s#/comm##')
path=""
[ -n "$pid" ] && path=$(sed 's/\x00/\n/g' /proc/$pid/environ 2>/dev/null | grep '^LD_LIBRARY_PATH=' | sed 's/^[^=]*=//')
if [ -n "$path" ]; then ok "library path taken from the TV's own interface program (SystemUI)"
else diff_ "no running SystemUI program to take the library path from: GAMES.md's way of setting LD_LIBRARY_PATH will not work as written"; fi
dirs=$(echo "$path:/lib:/usr/lib:/vendor/lib:/basic/lib:/system/lib" | sed 's/:/ /g')
find_lib() {    # prints the first place a library is found
  for d in $dirs; do [ -e "$d/$1" ] && { echo "$d/$1"; return; }; done
}
f=$(find_lib libdirectfb-1.4.so.0)
if [ -n "$f" ]; then ok "screen: DirectFB 1.4 ($f)"
else
  other=""
  for d in $dirs; do other="$other $(ls $d 2>/dev/null | grep -i '^libdirectfb' | awk 'NR==1')"; done
  other=$(echo $other)
  if [ -n "$other" ]; then stop "screen: DirectFB is here but not version 1.4 ($other): the screen code needs adapting"
  else stop "screen: no DirectFB library found: this TV's screen works some other way, and the screen code would need rewriting"; fi
fi
f=$(find_lib libmali.so)
if [ -n "$f" ]; then ok "GPU: ARM Mali driver ($f)"
else
  f=$(find_lib libEGL.so); [ -z "$f" ] && f=$(find_lib libEGL.so.1)
  if [ -n "$f" ]; then diff_ "GPU: no libmali.so, but an EGL library is here ($f): the programs load libmali.so by name and need a small change"
  else stop "GPU: no Mali driver and no EGL library found"; fi
fi
f=$(find_lib libasound.so.2)
if [ -n "$f" ]; then ok "sound: ALSA ($f)"; else stop "sound: no ALSA library (libasound.so.2) found"; fi
if grep -q "tvavs" /etc/asound.conf /usr/share/alsa/alsa.conf.d/* 2>/dev/null; then ok "sound: the shared output 'tvavs' is defined"
else diff_ "sound: no output called 'tvavs' found in the ALSA set-up: the programs then try 'plug:sharespeakout', and may be silent"; fi

# ---- memory, storage, security -------------------------------------------------------------------
total=$(awk '/^MemTotal/ {print int($2/1024)}' /proc/meminfo 2>/dev/null)
avail=$(awk '/^MemAvailable/ {print int($2/1024)}' /proc/meminfo 2>/dev/null)
if [ "${avail:-0}" -ge 600 ] 2>/dev/null; then ok "memory: $total MB in all, $avail MB available now"
elif [ "${avail:-0}" -ge 250 ] 2>/dev/null; then diff_ "memory: $total MB in all, $avail MB available now (test TV: about 850): Dreamcast and GZDoom may not fit"
else diff_ "memory: $total MB in all, ${avail:-?} MB available now: little room for anything but the small systems"; fi
if [ -d /APPS ]; then
  if : > /APPS/.tvcheck-write-test 2>/dev/null; then rm -f /APPS/.tvcheck-write-test; ok "/APPS exists and can be written to"
  else stop "/APPS exists but cannot be written to"; fi
  free=$(df -m /APPS 2>/dev/null | awk 'NR==2 {print $4}')
  [ -n "$free" ] && info "/APPS: $free MB free (programs without games: about 65 MB)"
else diff_ "no /APPS folder: the programs need a place they are allowed to run from; on the test TV that is /APPS"; fi
se=$(cat /sys/fs/selinux/enforce 2>/dev/null)
case "$se" in
  1) ok "SELinux is enforcing, as on the test TV (programs ran from under /APPS there)" ;;
  0) info "SELinux is present but not enforcing" ;;
  *) info "no SELinux here" ;;
esac

# ---- controllers ---------------------------------------------------------------------------------
if ls /dev/input/event* >/dev/null 2>&1; then
  n=$(ls /dev/input/event* | awk 'END {print NR}')
  ok "input devices: $n under /dev/input"
  grep -h "^N: Name" /proc/bus/input/devices 2>/dev/null | sed 's/^N: Name=/        /'
  if grep -q '6B controller' /proc/bus/input/devices 2>/dev/null; then info "the 8BitDo M30 2.4G receiver is plugged in: its buttons are the ones mapped"
  else info "only the 8BitDo M30 (2.4G receiver) has its buttons mapped; another pad will be seen but may need the table changed"; fi
else diff_ "no /dev/input/event devices: controllers and the remote will not be seen"; fi

# ---- verdict -------------------------------------------------------------------------------------
echo
if [ "$stops" -gt 0 ]; then
  echo "VERDICT: the ready-built programs will not run on this TV as they are ($stops STOP, $diffs DIFF)."
  echo "Do not run tvbench or the programs here. The STOP lines say what would have to change."
elif [ "$diffs" -gt 0 ]; then
  echo "VERDICT: this TV is close to the test TV but not the same ($diffs DIFF)."
  echo "Next: ./tvbench probe   (still shows nothing) to try the screen, GPU and sound libraries for real."
else
  echo "VERDICT: this TV matches the test TV in everything checked."
  echo "Next: ./tvbench probe   (still shows nothing), then ./tvbench for the on-screen test."
fi
