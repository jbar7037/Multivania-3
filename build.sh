#!/bin/bash
# Multivania III. Copyright (C) 2026 the Multivania contributors.
# SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY.
# Builds Multivania III.app natively for this Mac, from your own ROM in rom/cv3.nes.
# Needs only Apple's Command Line Tools (run: xcode-select --install).
set -e
cd "$(dirname "$0")"
ROM="rom/cv3.nes"
if ! xcode-select -p >/dev/null 2>&1; then
  echo "Apple's Command Line Tools are needed. Run:  xcode-select --install   then run this script again."
  exit 1
fi
[ -f "$ROM" ] || { echo "Missing $ROM: put your own copy of the ROM there (see \"Getting the ROM\" in README.md)."; exit 1; }

# 1. recompile the game's 6502 code to C (only if the generated code is missing or out of date)
SHA=$(python3 -c "import hashlib,sys; print(hashlib.sha1(open(sys.argv[1],'rb').read()[16:]).hexdigest())" "$ROM")
if ! grep -q "$SHA" gen/cv_tables.c 2>/dev/null || [ tools/recomp.py -nt gen/cv_tables.c ]; then
  echo "Recompiling 6502 code to C..."
  python3 tools/recomp.py "$ROM" gen $(ls tools/profile*.txt 2>/dev/null) || exit 1
fi

# 2. compile everything in parallel (the generated banks use -O1: -O2 takes minutes for no visible gain)
mkdir -p build/obj
CFLAGS="-arch arm64 -mmacosx-version-min=11.0 -Isrc -w"
pids=()
for f in gen/*.c; do
  o="build/obj/$(basename "$f" .c).o"
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ]; then
    clang $CFLAGS -O1 -c "$f" -o "$o" & pids+=($!)
  fi
done
clang $CFLAGS -O2 -c src/runtime.c -o build/obj/runtime.o & pids+=($!)
clang $CFLAGS -O2 -c src/sha1.c -o build/obj/sha1.o & pids+=($!)
clang $CFLAGS -O2 -c src/coop.c -o build/obj/coop.o & pids+=($!)
for m in src/*_mac.m; do
  clang $CFLAGS -O2 -fobjc-arc -c "$m" -o "build/obj/$(basename "$m" .m).o" & pids+=($!)
done
echo "Compiling (about a minute)..."
for p in "${pids[@]}"; do wait "$p"; done

# 3. link and bundle
APP="Multivania III.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
OBJS=(build/obj/cv_*.o build/obj/runtime.o build/obj/sha1.o build/obj/coop.o)
for m in src/*_mac.m; do OBJS+=("build/obj/$(basename "$m" .m).o"); done
clang -arch arm64 -mmacosx-version-min=11.0 "${OBJS[@]}" -o "$APP/Contents/MacOS/Multivania III" \
  -framework Cocoa -framework QuartzCore -framework AudioToolbox -framework CoreVideo -framework GameController -framework IOKit
cp mac/Info.plist "$APP/Contents/Info.plist"
# the app icon: see icon/README.md (first match wins)
ICON=mac/icon/AppIcon.icns
PNG=
if [ -f mac/local/AppIcon.icns ]; then ICON=mac/local/AppIcon.icns       # your private icon (never uploaded)
elif [ -f mac/local/icon.png ]; then PNG=mac/local/icon.png
elif [ -f icon/AppIcon.icns ]; then ICON=icon/AppIcon.icns
elif [ -f icon/icon.png ]; then PNG=icon/icon.png
elif [ ! -f "$ICON" ]; then PNG=mac/icon/AppIcon.png; fi           # the default, drawn by tools/mkicon.py
if [ -n "$PNG" ]; then
  # make an .icns from the PNG with the tools macOS comes with
  SET=build/AppIcon.iconset; rm -rf "$SET"; mkdir -p "$SET"
  for s in 16 32 128 256 512; do
    sips -z $s $s "$PNG" --out "$SET/icon_${s}x${s}.png" >/dev/null
    sips -z $((s*2)) $((s*2)) "$PNG" --out "$SET/icon_${s}x${s}@2x.png" >/dev/null
  done
  iconutil -c icns "$SET" -o build/AppIcon.icns && ICON=build/AppIcon.icns || echo "Couldn't convert $PNG: using the default icon"
fi
cp "$ICON" "$APP/Contents/Resources/AppIcon.icns"
touch "$APP"                                   # so Finder and the Dock pick up a changed icon
cp "$ROM" "$APP/Contents/Resources/cv3.nes"     # your ROM goes inside your own build: don't share the built app
codesign --force --deep -s - "$APP" >/dev/null 2>&1 || true
echo "Built $(pwd)/$APP"
