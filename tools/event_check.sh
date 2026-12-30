#!/usr/bin/env bash
# Check the seasonal event table (soulsilver3ds/platform/event_defs.h) on a PC: rules, dates, text lengths, the port bridge; with a dotnet 10 SDK
# also every gift with PKHeX (names printed, so a wrong id shows). No ROM, no 3DS tools. Run it after every change to the table.
set -eo pipefail
cd "$(dirname "$0")/.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; P=soulsilver3ds/platform
# render3ds.cpp includes the art header twice, once per section: both must survive that
printf '%s\n' '#define SS3DS_VAL_SUM' '#include "ss3ds_val_art.h"' '#undef SS3DS_VAL_SUM' '#define SS3DS_VAL_PAGE' '#include "ss3ds_val_art.h"' 'const void *a[] = { kVsPal, kVsRle, kVbPix, kVtPal, kVtRle, kVtSlot };' | g++ -w -fsyntax-only -I $P -x c++ -
gcc -w -I $P tools/xmas_test.c $P/xmas.c -o "$T/rules"; "$T/rules"
mkdir "$T/inc"; printf '%s\n' '#pragma once' '#include <stdint.h>' 'typedef int LightLock;' 'static inline void LightLock_Init(LightLock*l){*l=0;}' 'static inline void LightLock_Lock(LightLock*l){if(*l)__builtin_trap();*l=1;}' 'static inline int LightLock_TryLock(LightLock*l){if(*l)return 1;*l=1;return 0;}' 'static inline void LightLock_Unlock(LightLock*l){*l=0;}' > "$T/inc/3ds.h"
gcc -w -I "$T/inc" -I $P -DXMAS_DIR=\"$T/\" tools/event_bridge_test.c $P/xmas.c $P/xmas_bridge.c -o "$T/bridge"; TZ=UTC "$T/bridge" "$T/"
"$T/rules" gifts > "$T/gifts.txt"
DN=${DOTNET:-$(command -v dotnet || true)}
if [ -n "$DN" ]; then cp -r tools/xmas_pkhex "$T/pk"; (cd "$T/pk" && "$DN" run -- table "$T/gifts.txt" 2>&1 | grep -v warning); else cat "$T/gifts.txt"; echo "no dotnet: gifts NOT checked with PKHeX"; fi
