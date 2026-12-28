#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# 聲音助手測試（電腦）：假的 libcsd-client 把呼叫順序寫下來。用法：sh test/callsound.sh 暫存資料夾
cd "$(dirname "$0")/.." || exit 1; mkdir -p "$1/l" && T=$(cd "$1" && pwd) || exit 1; rm -f "$T/calls"; : > "$T/qmux"
echo 'int x_;' > "$T/e.c"; gcc -shared -fPIC "$T/e.c" -o "$T/e.so"; for l in mdmdetect idl diag qmiservices dsutils qmi_client_qmux qmi_encdec smemlog qmi_cci qmi_common_so ssaudio-client; do cp "$T/e.so" "$T/l/lib$l.so"; done
cat > "$T/c.c" <<'C'
#include <stdio.h>
#include <stdlib.h>
static int fails = 2; static int w(const char *n, long a, long b, long c, int r) { FILE *f = fopen(getenv("T_CALLS"), "a"); fprintf(f, "%s %lx %lx %lx\n", n, a & 0xffffffff, b, c); fclose(f); return r; }
int csd_client_init(int m) { return w("init", m, 0, 0, 0); } int csd_client_enable_device_config(int a, int b) { return w("config", a, b, 0, 0); }
int csd_client_enable_device(int a, int b, unsigned c) { return w("enable", a, b, c, fails-- > 0 ? -1 : 0); } int csd_client_disable_device(void) { return w("disable", 0, 0, 0, 0); }
int csd_client_start_voice(unsigned a, int b) { return w("start", a, b, 0, 0); } int csd_client_stop_voice(unsigned a, int b) { return w("stop", a, b, 0, 0); }
int csd_client_volume(unsigned a, int b, int c) { return w("volume", a, b, c, 0); } int csd_client_mic_mute(unsigned a, int b, int c) { return w("mute", a, b, c, 0); }
C
gcc -shared -fPIC "$T/c.c" -o "$T/l/libcsd-client.so"
S="gcc -g -fsanitize=address,undefined -Wall -Wextra -Itest/shim -DLIBDIR=\"$T/l\" -DQMUX=\"$T/qmux\" -DDELAY=1"
$S -DPEER="$(id -u)" -DNAME="\"CS_$$\"" callsound.c -o "$T/cs" -ldl && $S -DPEER=99999 -DNAME="\"CB_$$\"" callsound.c -o "$T/cb" -ldl || exit 1
export T_CALLS="$T/calls" T_OUT=1 ASAN_OPTIONS=detect_leaks=0
timeout 20 "$T/cs" > "$T/log" 2>&1 & T_CALLS="$T/callsb" timeout 6 "$T/cb" > "$T/logb" 2>&1 & sleep 2.5
python3 -I - "CS_$$" "CB_$$" "$T" <<'P'
import socket,struct,sys,time
a,b,T=sys.argv[1:]; s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM); snd=lambda n,*m:s.sendto(struct.pack('%di'%len(m),*m),'\0'+n)
snd(b,1,0); snd(b,2,0)
snd(a,2,0); snd(a,9,1); snd(a,1); snd(a,1,0,5); snd(a,1,7); snd(a,1,4); snd(a,3,3); snd(a,5,1)   # 沒有路徑、亂的指令：什麼都不做
snd(a,1,0); snd(a,2,0); snd(a,2,0); time.sleep(1.2); snd(a,3,5); snd(a,3,99); snd(a,1,0); snd(a,1,2); snd(a,5,1); snd(a,5,0); snd(a,4,0); time.sleep(.1); snd(a,4,0)
for p in(1,3,5): snd(a,1,p); snd(a,2,0); snd(a,4,0); time.sleep(.1)
time.sleep(.5); got=open(T+'/calls').read().split('\n')[:-1]; V='10c01000'
dev=lambda r,t:[f'config {r:x} {t:x} 0',f'enable {r:x} {t:x} 10010']
want=['init 0 0 0']+dev(7,0xea)*3+[f'start {V} 1 0','volume ffffffff 3c 14','volume ffffffff 64 14','volume ffffffff 64 14','disable 0 0 0']+dev(0xf,0xeb)+['mute ffffffff 1 14','mute ffffffff 0 14',f'stop {V} 1 0','disable 0 0 0']
for r,t in((0xa,0xd0),(0x30,0xf9),(0xa,0xdc)): want+=dev(r,t)+[f'start {V} 1 0','volume ffffffff 64 14',f'stop {V} 1 0','disable 0 0 0']
bad=[(i,x,y) for i,(x,y) in enumerate(zip(got+['-']*60,want+['-']*60)) if x!=y]
ref=open(T+'/logb').read().count('refused'); print('helper: %d calls checked, %d failures'%(len(want),len(bad)+(ref!=2)),bad[:5],'refused',ref)
P
command grep -iE "error|sanitizer" "$T/log" "$T/logb"; kill %1 %2 2>/dev/null; wait 2>/dev/null; true
