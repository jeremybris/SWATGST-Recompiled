#!/bin/bash
# Builds and prints only errors and the result.
cd "$(dirname "$0")/.." || exit 1
MSYS_NO_PATHCONV=1 cmd /c "tools\\build.bat -j 8 -- -k 0" > analysis/build.log 2>&1
grep -n "error:\|undefined symbol" analysis/build.log | cut -c1-260 | sort -u | head -30; tail -1 analysis/build.log
grep -q "BUILD OK" analysis/build.log
