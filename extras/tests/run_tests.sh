#!/bin/sh
# Build and run the host tests: the firmware's logic (app.cpp, thru.cpp) on a PC, with
# the Mikro, USB, flash and timers faked. Needs g++ (C++17). Run from anywhere.
set -u
cd "$(dirname "$0")"
mkdir -p build
CXX="${CXX:-g++}"
FLAGS="-std=gnu++17 -O1 -Wall -Wno-unused -include cstdint -include cstring -I stubs -I ../.."
pass=0; fail=0
for t in test*.cpp; do
  name="${t%.cpp}"
  if ! $CXX $FLAGS -o "build/$name" "$t" ../../app.cpp ../../thru.cpp fakes.cpp stubs/storage_fake.cpp; then
    echo "$name: BUILD FAILED"; fail=$((fail + 1)); continue
  fi
  if "build/$name" > "build/$name.log" 2>&1; then
    echo "$name: $(grep -i 'passed' "build/$name.log" | tail -1)"; pass=$((pass + 1))
  else
    echo "$name: FAILED (see extras/tests/build/$name.log)"; fail=$((fail + 1))
  fi
done
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
