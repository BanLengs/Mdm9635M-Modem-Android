#!/system/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# 通話中每 4 秒記下音效晶片哪些元件有通電；只讀狀態，最多 2 小時
D="/sys/kernel/debug/asoc/Pacific WM1840 Sound"; O=/data/local/tmp/snd14.txt; : > $O
E=$(($(date +%s) + 7200)); W=0
while [ $(date +%s) -lt $E ]; do
  if [ "$1" = once ] || dumpsys audio 2>/dev/null | grep -q "Actual mode = MODE_IN_C"; then W=1
    echo "== $(date +%T)" >> $O
    cd "$D/clearwater-codec/dapm"; for w in "IN1L PGA" "IN3L PGA" EQ3 EQ4 ISRC2DEC1 ISRC2DEC2 ISRC2DEC4 DSP2 DSP3 DSP4 DSP5 ASRC1L ASRC1IN1L ASRC1IN2L AIF2TX1 AIF2RX1 AIF4TX1 AIF4RX1 ISRC2INT1; do cat "$w" 2>/dev/null && echo; done >> $O; cd "$D/dapm"; for w in *; do cat "$w"; echo; done >> $O 2>/dev/null
    dmesg | grep -E "arizona|MAX98505.*mute|pacific" | tail -40 > /data/local/tmp/snd14_dm_$(($(date +%s) / 4 % 60)).txt
  fi
  [ "$1" = once ] && break; sleep 4
done
