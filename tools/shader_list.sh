#!/bin/bash
# Records the kinds of draw the game makes into src/game/shader_list.inc (see src/game/shader_list.cpp), in copies of the
# build under out/sweep, 8 at a time. What earlier runs left in analysis/list stays in the list.
#   tools/shader_list.sh play <seconds> <seed> <level>...    walks and shoots about in those levels, another way for each seed
#   tools/shader_list.sh script <seconds> <level or -> <input script>...
#   tools/shader_list.sh write                               puts what was recorded into shader_list.inc, then build
# After a change to PixelKey, FixedKey or PsoKey in sdk/runtime/gpu the lines no longer fit: empty analysis/list, record again
cd "$(dirname "$0")/.." || exit 1
mkdir -p analysis/list; here=$(cygpath -m "$PWD"); n=0
run() {  # name, seconds, level, script
    local slot=$((n % 8 + 1)); n=$((n + 1))
    XBE_SHADER_LIST="$here/analysis/list/$1.txt" SETTINGS=cheat_invincible=true,cheat_infinite_ammo=true NOBUILD=1 SLOT=$slot \
        LINES_OUT=1 bash tools/test.sh "sl-$1" "$2" "$3" "$4" > "analysis/sl-$1.out" 2>&1 &
    [ $((n % 8)) = 0 ] && wait
}
what=$1; shift
case $what in
play) secs=$1; seed=$2; shift 2
    for level in "$@"; do
        python -P tools/roam.py "$secs" "$seed-$level" > "analysis/list/$level-$seed.pad"
        run "$level-$seed" "$secs" "$level" "analysis/list/$level-$seed.pad"
    done; wait ;;
script) secs=$1; level=$2; shift 2; [ "$level" = - ] && level=
    for s in "$@"; do run "s$level-$(basename "$s" .txt)" "$secs" "$level" "$s"; done; wait ;;
write) ;;
*) sed -n 2,8p "$0"; exit 1 ;;
esac
cat analysis/list/*.txt | tr -d '\r' | LC_ALL=C sort -u > analysis/list.all
if [ "$what" = write ]; then sed 's/.*/"&",/' analysis/list.all > src/game/shader_list.inc; fi
echo "$(wc -l < analysis/list.all) kinds of draw recorded, $(wc -l < src/game/shader_list.inc) in the list"
