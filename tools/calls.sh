#!/bin/bash
# Lists the functions that contain an instruction matching a pattern, from the recompiled code's comments.
# usage: tools/calls.sh "call 0x002229B0"  (addresses have 8 digits)
cd "$(dirname "$0")/.." || exit 1
awk -v p="$1" '/^X86_FUNC\(__imp__sub_/{f=substr($0,21,8)} /^\t\/\/ /{ if (index($0,p)) print f": "substr($0,5) }' generated/game/*.cpp
