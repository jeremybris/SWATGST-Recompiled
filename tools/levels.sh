#!/bin/bash
# Starts levels directly (SWAT_LEVEL), walks and shoots, 8 at a time. usage: levels.sh <seconds,...> <level>...   -> analysis/lv_<level>.png/.log
cd "$(dirname "$0")/.." || exit 1
at=$1; shift; n=0
for l in "$@"; do
  s=$((n % 8 + 1))
  NOBUILD=1 SLOT=$s LINES_OUT=1 bash tools/test.sh "lv_$l" "$at" "$l" analysis/direct.txt > "analysis/lv_$l.out" 2>&1 &
  n=$((n+1)); [ $((n % 8)) = 0 ] && wait
done
wait
for l in "$@"; do
  g=analysis/lv_$l.log
  printf '%-6s %s %s\n' "$l" "$(grep -q 'not running\|no frame\|already running' "analysis/lv_$l.out" && grep -m1 'not running\|no frame\|already running' "analysis/lv_$l.out" || echo ok)" "$(grep -m1 -A1 'exception C' "$g" | cut -c13-120 | tr '\n' ' ')"
done
