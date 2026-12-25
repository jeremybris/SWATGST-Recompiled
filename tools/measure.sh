#!/bin/bash
# Frame times and sound level of one run. usage: SLOT=n tools/measure.sh <name> <end second> <level or ""> <script> [exe]
cd "$(dirname "$0")/.." || exit 1; S=${SLOT:-1}
(XBE_PERF=1 NOBUILD=1 SLOT=$S LINES_OUT=1 EXE=$5 bash tools/test.sh "$1" "$2" "$3" "$4" > "analysis/$1.out" 2>&1) &
powershell -NoProfile -ExecutionPolicy Bypass -Command "
Start-Sleep 3; \$end=(Get-Date).AddSeconds($2-6)
while((Get-Date) -lt \$end){ \$p=Get-Process SWATGST,SWATGST_Videos -EA SilentlyContinue | ? {\$_.Path -like '*\\sweep\\$S\\*'} | select -First 1
 if(\$p){ \$p.ProcessName + ' ' + (& tools/audio_level.ps1 -Id \$p.Id -Seconds 3)} else {Start-Sleep 1}}"
wait
