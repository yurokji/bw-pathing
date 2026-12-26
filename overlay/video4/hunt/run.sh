#!/bin/sh
# Builds two stripped targets from OpenBW's own vision code and hunts the fog switch in them.
# Linux only (/proc/PID/mem, gdb). It attacks nothing but the two programs it builds here.
set -e
here=$(cd "$(dirname "$0")" && pwd); out=${1:-$here/build}; mkdir -p "$out"
for t in target target_v2; do
  g++ -std=c++17 -O2 -w -DBW_PATHING_PLAY_UI -I"$here/../../../openbw" "$here/$t.cpp" -o "$out/$t"; strip -s "$out/$t"
done
cp "$here"/*.py "$out"; cd "$out"
for s in 1 2 3; do echo "== step $s"; python3 -I step$s.py "$out"; done
