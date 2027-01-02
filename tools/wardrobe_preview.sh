#!/usr/bin/env bash
# Draw the wardrobe screen on a PC and check its buttons: tools/wardrobe_preview.sh <output folder> [font.bin]. No ROM needed (see wardrobe_preview.cpp).
set -e
O=$(realpath "$1"); [ -n "$2" ] && G=$(realpath "$2"); cd "$(dirname "$0")/.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; P=soulsilver3ds/platform; mkdir "$T/inc" "$T/sd"
printf '%s\n' '#pragma once' '#include <stdint.h>' 'typedef int LightLock;' 'static inline void LightLock_Init(LightLock*l){*l=0;}' 'static inline void LightLock_Lock(LightLock*l){if(*l)__builtin_trap();*l=1;}' 'static inline int LightLock_TryLock(LightLock*l){if(*l)return 1;*l=1;return 0;}' 'static inline void LightLock_Unlock(LightLock*l){*l=0;}' > "$T/inc/3ds.h"
S="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined"
gcc -c -O1 -DACH_HOST_TEST -DACH_DIR=\"$T/\" -I $P $P/achievements.c -o "$T/ach.o"
gcc -c -O1 -w -I $P tools/sharp_text_font_host.c -o "$T/font.o"
gcc -c $S -I $P $P/xmas.c -o "$T/xmas.o"
gcc -c $S -Wall -I "$T/inc" -I $P -DXMAS_DIR=\"$T/sd/\" $P/xmas_bridge.c -o "$T/bridge.o"
python3 tools/xmas_art/font_stub.py "$T/xt_font.h"
g++ $S -w -I "$T" -I $P tools/wardrobe_preview.cpp "$T"/*.o -o "$T/preview"
ASAN_OPTIONS=detect_leaks=0 "$T/preview" "$O/w" "$T/sd/" $G
