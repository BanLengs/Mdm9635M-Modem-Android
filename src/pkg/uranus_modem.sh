#!/system/bin/sh
# UranusOS: starts the Qualcomm modem after boot (SM-G9250). Runs as radio, no root.
# Switch it off:  setprop persist.vendor.uranus.modem 0   and reboot
# Restart only the modem while the phone keeps running:  setprop debug.uranus.modem restart
# If the phone went down twice in a row while the modem was starting, one boot is skipped.
T=${URANUS_T:-}
C=$T/data/vendor/uranus_ril/autostart
S=$T/sys/bus/msm_subsys/devices/subsys0/state
say() { log -t uranus_modem "$1"; }
# everything after the modem was told to start: wait, start qmuxd, set the voice domain
up() {
  i=0; while [ $i -lt 40 ]; do read s < "$S"; [ "$s" = ONLINE ] && break; i=$((i + 1)); sleep 1; done
  if [ "$s" != ONLINE ]; then say "modem is $s after $i s, stopped"; setprop debug.uranus.mdm 0; return 1; fi
  say "modem online after $i s"
  sleep 1; setprop debug.uranus.qmi 1
  # prefer VoLTE for voice; lasts until the modem is switched off. Skip it:  setprop persist.vendor.uranus.vdomain 0
  if [ "$(getprop persist.vendor.uranus.vdomain)" = 0 ]; then say "voice domain left alone"
  else sleep 1; $T/system/bin/uranus_voicedomain 3 >/dev/null 2>&1; say "voice domain: $?"; fi
}
if [ "$1" = restart ]; then
  say "restart asked for"; setprop debug.uranus.qmi 0; setprop debug.uranus.mdm 0
  i=0; while [ $i -lt 30 ]; do read s < "$S"; [ "$s" = OFFLINE ] && break; i=$((i + 1)); sleep 1; done
  [ "$s" = OFFLINE ] || { say "modem is still $s after $i s, not started again"; exit 1; }
  # init needs a moment to clean up the old helpers, the RIL adapter to start over
  say "modem off after $i s"; sleep 5; setprop debug.uranus.mdm 1; up; exit $?
fi
[ "$(getprop persist.vendor.uranus.modem)" = 0 ] && { say "switched off"; exit 0; }
[ "$(getprop debug.uranus.mdm)" = 1 ] && { say "already started by hand"; exit 0; }
n=0; [ -f "$C" ] && read n < "$C"
case "$n" in 0|1) ;; 2) echo 0 > "$C"; say "went down twice while starting, not started this time"; exit 0 ;; *) n=0 ;; esac
echo $((n + 1)) > "$C" || { say "cannot write the start counter, not started"; exit 1; }
sync
# before the modem runs there can be no call, so the sound test cannot disturb one
$T/vendor/bin/uranus_audiowarm; say "sound tuning: $?"
setprop debug.uranus.mdm 1
up || { echo 0 > "$C"; exit 1; }
sleep 60
read s < "$S"; echo 0 > "$C"; say "still $s after 60 s"
