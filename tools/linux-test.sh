#!/bin/bash
# Runs the Linux build on a hidden X display and pictures the window at given moments.
# usage: tools/linux-test.sh <name> <seconds,seconds,...> [input script]
#   SWAT_BUILD_DIR the build, SWAT_ASSETS the game's files or folder with its .iso, SWAT_RUN the folder of the test copies
#   SLOT=n runs beside others, SIZE=640x480, SET=a=1,b=2 adds settings, SWAT_LEVEL as on Windows,
#   SCREEN=1280x960 the display's size, else the window's,
#   EXE=SWATGST_Videos starts the video program, KEYS=12:F10,14:Down sends keys at those seconds (xdotool's names),
#   MOUSE=20:300:0 moves the mouse by so many counts. Needs Xvfb, xdotool and ImageMagick.
set -u
name=$1; at=$2; script=${3:-}
root="$(cd "$(dirname "$0")/.." && pwd)"
build="${SWAT_BUILD_DIR:-$root/out/build/linux-release}"
slot=${SLOT:-0}; exe=${EXE:-SWATGST}; size=${SIZE:-640x480}
run="${SWAT_RUN:-$root/out/sweep-linux}/$slot"
mkdir -p "$run"
for f in SWATGST SWATGST_Videos libdxcompiler.so compiler; do ln -sfn "$build/$f" "$run/$f"; done
# the program finds its folder by its own path, so the executables are copies and not links
for f in SWATGST SWATGST_Videos; do rm -f "$run/$f"; cp -p "$build/$f" "$run/$f"; done
for f in SWATGST.so SWATGST_Videos.so SWATGST_built.txt SWATGST_Videos_built.txt; do
    [ -e "$build/$f" ] && [ -z "${FRESH:-}" ] && ln -sfn "$build/$f" "$run/$f"
done
ln -sfn "${SWAT_ASSETS:-$root/assets}" "$run/assets"
{ echo "display_mode = '${DISPLAY_MODE:-windowed}'"; echo "width = ${size%x*}"; echo "height = ${size#*x}"
  echo "pause_on_focus_loss = false"; tr ',' '\n' <<< "${SET:-}"; } > "$run/settings.toml"
rm -rf "$run/logs"
d=$((70 + slot))
Xvfb :$d -screen 0 ${SCREEN:-$size}x24 -nolisten tcp > "$run/xvfb.log" 2>&1 & xvfb=$!
sleep 1
export DISPLAY=:$d SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}
# a gamepad on this PC, or another test's virtual one, would play along: PADS=1 lets them
[ -n "${PADS:-}" ] || export SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x0000/0x0001
export XBE_VERBOSE=1 SWAT_INPUT_T0=$(date +%s%3N)
[ -n "$script" ] && export SWAT_INPUT_SCRIPT="$(realpath "$script")"
cd "$run"
"./$exe" > run.out 2>&1 & pid=$!
start=$(date +%s.%N)
until_s() { local w; w=$(awk "BEGIN{w=$1-($(date +%s.%N)-$start); print (w > 0 ? w : 0)}"); sleep "$w"; }
{ for t in ${at//,/ }; do echo "$t shot -"; done
  for k in $(tr ',' ' ' <<< "${KEYS:-}"); do echo "${k%%:*} key ${k#*:}"; done
  for m in $(tr ',' ' ' <<< "${MOUSE:-}"); do echo "${m%%:*} mouse ${m#*:}"; done; } | sort -g > steps
while read -r t what arg; do
    until_s "$t"
    kill -0 $pid 2>/dev/null || { echo "${t}s: the game is not running"; break; }
    case $what in
        shot) import -window root "$run/$name-$t.png"; echo "${t}s: $run/$name-$t.png" ;;
        key) xdotool keydown "$arg"; sleep 0.15; xdotool keyup "$arg" ;;
        mouse) xdotool mousemove_relative -- ${arg/:/ } ;;
    esac
done < steps
if kill -0 $pid 2>/dev/null; then
    ps -o %cpu=,rss= -p $pid
    kill -TERM $pid
    for _ in 1 2 3 4 5 6 7 8 9 10; do kill -0 $pid 2>/dev/null || break; sleep 0.5; done
    kill -0 $pid 2>/dev/null && { echo "did not end on SIGTERM"; kill -KILL $pid; }
fi
wait $pid; echo "exit code $?"
kill $xvfb
