#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# 完整流程測試（電腦）：假外殼＋假原廠 RIL。用法：sh test/flow.sh 暫存資料夾。兩組互不相關，同時跑
cd "$(dirname "$0")/.." || exit 1; [ -n "$1" ] || { echo "usage: flow.sh TEMPDIR"; exit 1; }; mkdir -p "$1" || exit 1; D=$(cd "$1" && pwd)
make_one() {
    T=$D/$1; mkdir -p "$T/uranus_ril" "$T/store" || return 1; S="gcc -g -Wall -Wextra -fPIC -shared"
    $S test/mshell.c -Wl,-soname,libril_sem.so -Wl,--unresolved-symbols=ignore-all -o "$T/libril_sem.so" && $S -Wno-unused-result test/mstock.c -Wl,--unresolved-symbols=ignore-all -o "$T/uranus_ril/libsec-ril.so" && $S test/mcut.c -o "$T/libcutils.so" || return 1
    echo 'int x_;' > "$T/e.c"; $S "$T/e.c" -o "$T/e.so" || return 1
    for l in mdmdetect diag dsutils xml configdb idl qmiservices qmi_client_qmux qmi qcci_legacy rmnetctl rilutils protobuf-cpp-full peripheral_client ril ril-qcril-hook-oem; do cp "$T/e.so" "$T/uranus_ril/lib$l.so"; done
    echo 'long qmi_wds_start_nw_if(long a,long b,long c,long d,long e,long f){return a*100000+b*10000+c*1000+d*100+e*10+f;} long qmi_wds_create_profile(long a,long b,long c,long d,long e,long f){return a+b+c+d+e+f;}' > "$T/q.c"; $S "$T/q.c" -Wl,-soname,libqmi.so -o "$T/uranus_ril/libqmi.so" || return 1
    echo hello > "$T/file"; : > "$T/qmux"; chmod 755 "$T/qmux"; : > "$T/store/boot"
    sed "s#\"/data/vendor/uranus_ril/\"#\"$T/store/\"#" guard.inc | sed -E 's/^int uranus_(qmi|if)_ok/__attribute__((visibility("default"))) &/' > "$T/guard.inc"; cp rild.c conv.h sound.inc "$T/"
    gcc -g -Wall -Wextra -Wno-unused-result -Itest/shim -fvisibility=hidden -rdynamic -DLEAVE_WAIT=15 -DINIT_WAIT=${WAITX:-90} -DSND_UID="${UIDX:-$(id -u)}" -DSND_NAME="\"SNDT_$1_$$\"" -DSND_HELPER="\"SNDH_$1_$$\"" -DSTATE="\"$T/state\"" -DQMUX="\"$T/qmux\"" -DSHELL="\"$T/libril_sem.so\"" -DBOOTID="\"/proc/sys/kernel/random/boot_id\"" "$T/rild.c" conv.c -o "$T/rild" -ldl -lpthread
}
run() { ( cd "$T" && { [ "$1" = again ] && echo ONLINE || echo OFFLINE; } > state && T_SND=SNDT_$(basename "$T")_$$ T_HLP=SNDH_$(basename "$T")_$$ T_STATE=$T/state T_FILE=$T/file LD_LIBRARY_PATH=$T T_MODE=$1 timeout 100 ./rild "$T/uranus_ril" > "out_$2.txt" 2> "err_$2.txt"; echo "$2 exit $?"; head -20 "out_$2.txt" ); }
size() { wc -c < "$1/store/boot"; }
# 數據機離線後要自己結束（exit 0），下一輪可以再載入；數據機在線時重啟（當掉）不可再載入
one() { make_one one || { echo "BUILD FAILED one"; return; }; run first first; echo "marker after the modem went away: $(size "$T") bytes (must be 0)"; run first secondround; echo "protected file: $(cat "$T/file")"; }
three() { make_one three || { echo "BUILD FAILED three"; return; }; cat /proc/sys/kernel/random/boot_id > "$T/store/boot"; run again again; echo "marker with the modem online: $(size "$T") bytes (must be 37)"; }
two() { make_one two || { echo "BUILD FAILED two"; return; }; ( export T_CRASH=1; run first crash ); run again aftercrash; ( UIDX=99999; make_one bad && export T_BADUID=1 && cp "$D/two/store/boot" "$T/store/boot" && run again wronguser )
    ( WAITX=5; make_one hang && export T_HANG=1 && run first hang )
    ( cd "$T" && LD_LIBRARY_PATH=$T ./rild check > c.txt 2>&1; echo "check without stock files exit $? (must be 1)"; mv libril_sem.so gone; LD_LIBRARY_PATH=$T timeout 3 ./rild > w.txt 2>&1; echo "service without shell exit $? (must be 124, waiting)" ); }
one > "$D/one.txt" 2>&1 & two > "$D/two.txt" 2>&1 & three > "$D/three.txt" 2>&1 & wait; cat "$D/one.txt" "$D/two.txt" "$D/three.txt"
# SIM 驗證的內容不可出現在紀錄
if command grep -lE "A{12}|db0811|2wgR|73519|7#7|[^0-9]000[^0-9]" "$D"/*/err_*.txt; then echo "FAIL secret in the log"; else echo "secret: 0 failures"; fi
