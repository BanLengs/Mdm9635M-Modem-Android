# SPDX-License-Identifier: GPL-2.0-only
# tests pkg/uranus_modem.sh with fake getprop/setprop/log/sleep. usage: autostart.sh TEMPDIR
D=$1/as; mkdir -p $D/bin; P=$(cd "$(dirname "$0")/../.."; pwd)/pkg/uranus_modem.sh; bad=0
printf '#!/bin/sh\ncat "$T/p_$1" 2>/dev/null\n' > $D/bin/getprop; printf '#!/bin/sh\necho "$1=$2" >> $T/set\n[ "$1=$2" = debug.uranus.mdm=1 ] && [ -z "$DEAD" ] && echo ONLINE > $T/sys/bus/msm_subsys/devices/subsys0/state\n[ "$1=$2" = debug.uranus.mdm=0 ] && [ -z "$STUCK" ] && echo OFFLINE > $T/sys/bus/msm_subsys/devices/subsys0/state\nexit 0\n' > $D/bin/setprop
printf '#!/bin/sh\necho "log $3" >> $T/set\n' > $D/bin/log; printf '#!/bin/sh\n[ "$1" = 60 ] && [ -n "$CRASH" ] && kill -9 $PPID\nexit 0\n' > $D/bin/sleep; printf '#!/bin/sh\nexit 0\n' > $D/bin/sync; chmod 755 $D/bin/*
OFF="debug.uranus.qmi=0 debug.uranus.mdm=0 "
run() { # name start-count props... ; env DEAD/CRASH
  export T=$D/t; rm -rf "$D/t"; mkdir -p $T/data/vendor/uranus_ril $T/sys/bus/msm_subsys/devices/subsys0 $T/vendor/bin; echo ${ST:-OFFLINE} > $T/sys/bus/msm_subsys/devices/subsys0/state
  printf '#!/bin/sh\necho warm >> $T/set\n' > $T/vendor/bin/uranus_audiowarm; chmod 755 $T/vendor/bin/uranus_audiowarm; mkdir -p $T/system/bin; printf '#!/bin/sh\necho vd$1 >> $T/set\nexit ${VDRC:-0}\n' > $T/system/bin/uranus_voicedomain; chmod 755 $T/system/bin/uranus_voicedomain; [ "$1" = - ] || echo "$1" > $T/data/vendor/uranus_ril/autostart
  [ -n "$2" ] && echo "$3" > $T/p_$2; URANUS_T=$T PATH=$D/bin:$PATH $SH_ $P $ARG >/dev/null 2>&1; r=$?; c=$(cat $T/data/vendor/uranus_ril/autostart 2>/dev/null); s=$(grep -v ^log $T/set 2>/dev/null | tr '\n' ' '); }
ck() { if [ "$c|$s" = "$2" ]; then echo "PASS $1"; else echo "FAIL $1: $c|$s"; bad=1; fi; }
N="warm debug.uranus.mdm=1 debug.uranus.qmi=1 "; G="${N}vd3 "
for SH_ in dash "bash --posix"; do
run -; ck "first boot" "0|$G"; run 1; ck "after one crash" "0|$G"; run 2; ck "two crashes: skip" "0|"; run junk; ck "damaged counter" "0|$G"
run 0 persist.vendor.uranus.modem 0; ck "switched off" "0|"; run 0 persist.vendor.uranus.modem 1; ck "switched on" "0|$G"; run 0 debug.uranus.mdm 1; ck "by hand" "0|"
run 0 persist.vendor.uranus.vdomain 0; ck "voice domain switched off" "0|$N"; VDRC=1; export VDRC; run 0; ck "voice domain fails, start goes on" "0|$G"; unset VDRC
DEAD=1; export DEAD; run 0; ck "modem never online" "0|warm debug.uranus.mdm=1 debug.uranus.mdm=0 "; unset DEAD
CRASH=1; export CRASH; run 0; ck "goes down once" "1|$G"; run 1; ck "goes down twice" "2|$G"; unset CRASH
ARG=restart ST=ONLINE; export ST; run 0; ck "restart" "0|${OFF}debug.uranus.mdm=1 debug.uranus.qmi=1 vd3 "; run 0 debug.uranus.mdm 1; ck "restart after automatic start" "0|${OFF}debug.uranus.mdm=1 debug.uranus.qmi=1 vd3 "
STUCK=1; export STUCK; run 0; ck "restart: modem does not go off" "0|$OFF"; unset STUCK; DEAD=1; export DEAD; run 0; ck "restart: modem does not come back" "0|${OFF}debug.uranus.mdm=1 debug.uranus.mdm=0 "; unset DEAD
ST=OFFLINE; run 0; ck "restart when it was already off" "0|${OFF}debug.uranus.mdm=1 debug.uranus.qmi=1 vd3 "; ARG= ; unset ST
done; exit $bad
