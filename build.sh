#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# NDK=/path/to/android-ndk-r27c sh build.sh   -> out/
set -e; cd "$(dirname "$0")"; : "${NDK:?set NDK to the folder of the Android NDK r27c}"
B="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"; A="$B/aarch64-linux-android30-clang"; mkdir -p out
C="$A -O2 -Wall -Wextra -fno-builtin -Wl,-z,max-page-size=4096 -Wl,--hash-style=both"
$C -fPIE -pie -fvisibility=hidden -rdynamic src/adapt/rild.c src/adapt/conv.c -llog -ldl -o out/uranus_rild
"$B/armv7a-linux-androideabi30-clang" -Os -Wall -Wextra -fPIE -pie -fvisibility=hidden -rdynamic src/adapt/callsound.c -llog -ldl -o out/uranus_callsound
"$A" -Os -Wall -Wextra -fPIE -pie -Wl,-z,max-page-size=4096 src/adapt/audiowarm.c -llog -o out/uranus_audiowarm
"$A" -Os -Wall -Wextra -fPIE -pie -Wl,-z,max-page-size=4096 src/adapt/voicedomain.c -llog -ldl -o out/uranus_voicedomain
$C -fPIC -shared -Wl,-soname,libperipheral_client.so src/ril/stub_pm.c -o out/libperipheral_client.so
$C -fPIC -shared -Wl,-soname,libril.so src/ril/stub_ril.c -o out/libril.so
# research tools, not part of the flash package
$C -fPIE -pie -fvisibility=hidden -rdynamic src/ril/loadtest.c -llog -ldl -o out/uranus_ril_loadtest
for n in mdm_query qmuxd_query; do $C -fPIE -pie src/qmi/$n.c -llog -ldl -o out/uranus_$n; done
"$B/llvm-strip" out/uranus_* out/lib*.so
for f in prebuilt/*; do n=${f##*/}; [ "$n" = SHA256SUMS ] && continue; if cmp -s "$f" "out/$n"; then echo "same as prebuilt: $n"; else echo "DIFFERENT from prebuilt: $n"; fi; done
