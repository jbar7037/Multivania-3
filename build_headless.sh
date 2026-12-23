#!/bin/sh
# test harness build (Linux): regenerates the C from the ROM when needed
set -e
cd "$(dirname "$0")"
mkdir -p build gen
if [ ! -f gen/cv_tables.c ] || [ tools/recomp.py -nt gen/cv_tables.c ]; then
  python3 tools/recomp.py rom/cv3.nes gen ${PROFILE:-}
  rm -f build/cv_*.o
fi
for f in gen/cv_*.c; do o=build/$(basename $f .c).o; [ -f $o ] && [ $o -nt $f ] || gcc -O1 -w -Isrc -c $f -o $o & done; wait
gcc -O2 -Wall -Wno-misleading-indentation -Isrc -Igen -o build/cv3_headless src/main_headless.c src/runtime.c src/coop.c src/sha1.c build/cv_*.o -lm
