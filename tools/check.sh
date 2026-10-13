#!/bin/sh
# Builds and runs everything that can be checked without hardware:
# unit tests and the end-to-end simulation, each with an old and a new
# C++ standard. Run from anywhere: tools/check.sh
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
for std in gnu++11 gnu++2b; do
  echo "=== unit tests ($std) ==="
  make -s -C "$root/test" STD=$std
  echo "=== simulation ($std) ==="
  make -s -C "$root/tools/hostsim" STD=$std
done
echo "All checks passed."
