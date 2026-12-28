# SPDX-License-Identifier: GPL-2.0-only
# tests voicedomain.c with pretend libraries. usage: voicedomain.sh TEMPDIR
cd "$(dirname "$0")"; D=$1/vd; mkdir -p $D/android; bad=0
printf '#define ANDROID_LOG_INFO 4\n#define __android_log_write(a,b,c) ((void)0)\n' > $D/android/log.h
gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -I$D ../voicedomain.c -ldl -o $D/vd || exit 1
gcc -O1 -shared -fPIC fakeqmi.c -o $D/libqmi_cci.so && ln -sf libqmi_cci.so $D/libqmiservices.so || exit 1
S=33:1701000023040003000000; Z=33:1701000023040000000000
ck() { n=$1 m=$2 st=$3 a=$4 rc=$5 want=$6; e=$(M=$m START=$st ASAN_OPTIONS=detect_leaks=0 LD_LIBRARY_PATH=$D $D/vd $a 2>&1 >$D/o); r=$?; [ "$r|$e" = "$rc|$want" ] && echo "PASS $n" || { echo "FAIL $n: $r|$e"; bad=1; }; }
ck "0 to 3" - 0 3 0 "34: $S 34: rel"; ck "no argument means 3" - 0 "" 0 "34: $S 34: rel" 
ck "already 3" - 3 3 0 "34: rel"; ck "back to 0" - 3 0 0 "34: $Z 34: rel"; ck "read only" - 2 get 0 "34: rel"
ck "late modem" late 0 3 0 "34: $S 34: rel"; ck "no modem" down 0 3 1 ""; ck "timeout" timeout 0 3 1 "34: rel"; ck "refused" reject 0 3 1 "34: $S rel"
ck "ignored" ignored 0 3 1 "34: $S 34: rel"; ck "field missing" nofield 0 3 1 "34: rel"; ck "strange value" odd 0 3 1 "34: rel"; ck "cut answer" cut 0 3 1 "34: rel"; ck "empty answer" empty 0 3 1 "34: rel"
ck "no object" noobj 0 3 1 ""; ck "bad argument" - 0 1 2 ""
exit $bad
