#!/bin/bash
# Several runs side by side. usage: boots.sh <seconds,...> <name>[:<input script>][:<env=value>] ...
cd "$(dirname "$0")/.." || exit 1
at=$1; shift; n=1
for r in "$@"; do
  IFS=: read -r name script env <<< "$r"
  ( [ -n "$env" ] && export "$env"; NOBUILD=1 SLOT=$n LINES_OUT=${LINES_OUT:-25} bash tools/test.sh "$name" "$at" "" "$script" > "analysis/$name.out" 2>&1 ) &
  n=$((n+1)); sleep 1
done
wait
for r in "$@"; do echo "=== ${r%%:*}"; cat "analysis/${r%%:*}.out"; done
