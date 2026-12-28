#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build OneUI9.0_Mdm9635M_Patch.zip and its revert package.
  python3 make_patch.py ROM_DIR BOOT.img OFF_BOOT.img OUT_DIR
ROM_DIR  files of the ROM, see docs (rom files); BOOT.img from make_boot.py; OFF_BOOT.img = boot image the revert package installs."""
import sys, os, hashlib, zipfile, subprocess, tempfile
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + "/"
rd = lambda p: open(p, "rb").read(); md = lambda b: hashlib.md5(b).hexdigest()
def need(c, m):
    if not c: raise SystemExit("STOP: " + m)
SH = r'''#!/sbin/sh
# @TITLE@
OUTFD=$2
ZIP=$3
W=/tmp/s6mdm
V=/tmp/s6vnd
S=/tmp/s6sys
BK=/data/media/0/UranusOS_boot_backup
PAY=@PAY@
STK=
ui_print() { echo "ui_print $1" >> /proc/self/fd/$OUTFD; echo "ui_print" >> /proc/self/fd/$OUTFD; }
cleanup() { sync; umount $V 2>/dev/null; umount $S 2>/dev/null; rm -rf $W; }
die() { ui_print "ERROR: $1"; cleanup; exit 1; }
md() { if [ -e "$1" ]; then md5sum "$1" 2>/dev/null | cut -d' ' -f1; else echo -; fi; }
bmd() { dd if=$B bs=4096 count=7168 2>/dev/null | md5sum | cut -d' ' -f1; }
flush() { sync; echo 3 > /proc/sys/vm/drop_caches 2>/dev/null; }
lab() { ls -Z "$1" 2>/dev/null | grep -o 'u:object_r:[a-z0-9_]*:s0'; }
mode() { LB=$(lab "$1"); set -- $(ls -ln "$1" 2>/dev/null); echo "$1 $3 $4 $LB"; }
free() { set -- $(df -k "$1" | tail -n 1); while [ $# -gt 3 ]; do shift; done; echo $1; }
path() { if [ "$1" = V ]; then echo "$V/$2"; else echo "$S/$2"; fi; }
dirs() {
  for D in "$V/lib64/uranus_ril $V/lib64/libsec-ril.so" "$V/lib/uranus_snd $V/lib/libcutils.so"; do
    set -- $D
    [ -d $1 ] && continue
    mkdir $1 && chown 0:2000 $1 && chmod 755 $1 && chcon "$(lab $2)" $1 || return 1
  done
  mkdir -p $S/firmware $S/cpdump && chown 1000:1000 $S/firmware $S/cpdump && chmod 771 $S/firmware $S/cpdump
}
# only removes them when empty
nodirs() { rmdir $V/lib64/uranus_ril $V/lib/uranus_snd $S/firmware $S/cpdump 2>/dev/null; }
# fixes 3 bytes in a copy of the phone's own libaudioroute.so; the result is checked before anything is written
fix() {
  cat $W/old/$1 > $W/payload/$1
  printf '@BYTES@' | dd of=$W/payload/$1 bs=1 seek=@SEEK@ conv=notrunc 2>/dev/null
  [ "$(md $W/payload/$1)" = $2 ]
}
# put SOURCE TARGET MD5 LIKE
put() {
  if [ -e "$2" ]; then P=$(mode "$2"); cat "$1" > "$2"
  else
    LB=$(lab "$4")
    case "$2" in */bin/*) O=0:2000; M=755; P="-rwxr-xr-x 0 2000 $LB" ;; *.sh) O=0:0; M=755; P="-rwxr-xr-x 0 0 $LB" ;; *) O=0:0; M=644; P="-rw-r--r-- 0 0 $LB" ;; esac
    cat "$1" > "$2"; chown $O "$2"; chmod $M "$2"; chcon "$LB" "$2"
  fi
  sync; [ "$(md "$2")" = "$3" ] && [ "$(mode "$2")" = "$P" ]
}
back() {
  R=0
  while read N D F A T L; do
    X=$(path $D $F)
    if [ -e $W/old/$N ]; then M=$(md $W/old/$N); [ "$(md $X)" = "$M" ] || put $W/old/$N $X $M $(path $D $L) || R=1; else rm -f $X; fi
  done < $W/payload/list
  [ $KEEP = 1 ] || nodirs
  [ $R = 0 ] && die "write failed, everything put back"
  die "write failed. Flash the revert package"
}
ui_print "@TITLE@"
BL=$(tr ' ' '\n' < /proc/cmdline | grep '^androidboot.bootloader=' | head -n 1 | cut -d= -f2)
case "$BL" in G9250*) ;; *) die "only for SM-G9250 (Qualcomm modem), this is $BL. Nothing changed" ;; esac
BY=$(ls -d /dev/block/platform/*/by-name 2>/dev/null | head -n 1)
B=$BY/BOOT
[ -e "$BY/VENDOR" ] && [ -e "$BY/SYSTEM" ] && [ -e "$B" ] || die "partitions not found. Nothing changed"
rm -rf $W; mkdir -p $W/old $W/x $V $S
unzip -o "$ZIP" payload/list -d $W >/dev/null 2>&1
[ "$(md $W/payload/list)" = @LIST@ ] || die "payload damaged. Nothing changed"
unzip -o "$ZIP" payload/boot.img -d $W >/dev/null 2>&1
[ "$(md $W/payload/boot.img)" = $PAY ] || die "boot image damaged. Nothing changed"
while read N D F A T L; do
  case "$N $T" in s*|p*|*" -") continue ;; esac
  unzip -o "$ZIP" payload/$N -d $W >/dev/null 2>&1
  [ "$(md $W/payload/$N)" = $T ] || die "payload $N damaged. Nothing changed"
done < $W/payload/list
CUR=$(bmd)
case "$CUR" in @OK@) ;; *) die "BOOT is not from UranusOS (rooted or other kernel). Put the UranusOS boot back first. Nothing changed" ;; esac
umount $V 2>/dev/null; umount $S 2>/dev/null; umount /vendor 2>/dev/null; umount /system 2>/dev/null
mount -t ext4 -o rw "$BY/VENDOR" $V || die "mount vendor failed. Nothing changed"
mount -t ext4 -o rw "$BY/SYSTEM" $S || die "mount system failed. Nothing changed"
[ "$(md $V/lib64/libril_sem.so)" = 420ac25cb6e942392936f7ef2ed1606e ] || die "this is not UranusOS One UI 9. Nothing changed"
mount /data 2>/dev/null
KEEP=0; [ -d $S/firmware ] && KEEP=1
TODO=0
[ "$CUR" = $PAY ] || TODO=1
MISS=0
while read N D F A T L; do
  X=$(path $D $F); C=$(md $X)
  if [ "$C" != $T ]; then
    TODO=1
    case "|$A|" in *"|$C|"*) ;; *) die "$F is a different version. Nothing changed" ;; esac
    case "$N" in s*) MISS=1 ;; esac
  fi
  if [ "$C" != - ]; then cat $X > $W/old/$N; [ "$(md $W/old/$N)" = "$C" ] || die "backup failed. Nothing changed"; fi
  case "$N" in p*) [ "$C" = $T ] || fix $N $T || die "$F could not be prepared. Nothing changed" ;; esac
done < $W/payload/list
@PRE@dd if=$B of=$W/old.img bs=4096 count=7168 2>/dev/null
[ "$(md $W/old.img)" = "$CUR" ] || die "boot backup failed. Nothing changed"
@BACKUP@while read N D F A T L; do
  X=$(path $D $F)
  if [ $T = - ]; then rm -f $X; [ -e $X ] && back; continue; fi
  [ "$(md $X)" = $T ] && continue
  case "$N" in s*) Y=$W/x/stock/$D/$F ;; *) Y=$W/payload/$N ;; esac
  put $Y $X $T $(path $D $L) || back
done < $W/payload/list
if [ "$CUR" != $PAY ]; then
  ui_print "Writing the kernel..."
  dd if=$W/payload/boot.img of=$B bs=4096 conv=notrunc 2>/dev/null
  flush
  if [ "$(bmd)" != $PAY ]; then
    dd if=$W/old.img of=$B bs=4096 conv=notrunc 2>/dev/null
    flush
    [ "$(bmd)" = "$CUR" ] || die "kernel write failed. DO NOT REBOOT, flash the revert package"
    back
  fi
fi
@POST@cleanup
@DONE@
exit 0
'''
PRE = r'''[ $TODO = 0 ] && { cleanup; ui_print "Already done, nothing changed."; exit 0; }
if [ $MISS = 1 ]; then
  for D in "$(dirname "$ZIP")" /sdcard /data/media/0 /external_sd /usb_otg; do
    [ -f "$D/OneUI9.0_Mdm9635M_Stock.zip" ] && { STK="$D/OneUI9.0_Mdm9635M_Stock.zip"; break; }
  done
  [ -n "$STK" ] || die "OneUI9.0_Mdm9635M_Stock.zip not found. Make it from your own firmware and put it next to this zip. Nothing changed"
  ui_print "Stock modem files: $STK"
  while read N D F A T L; do
    case "$N" in s*) ;; *) continue ;; esac
    unzip -o "$STK" "stock/$D/$F" -d $W/x >/dev/null 2>&1
    [ "$(md "$W/x/stock/$D/$F")" = $T ] || die "$F in the stock zip is missing or a different version. Nothing changed"
  done < $W/payload/list
  [ "$(free $V)" -gt 20000 ] || die "vendor is full. Nothing changed"
fi
[ -d /data/vendor ] && [ -d /data/media/0 ] || die "data not readable. Unlock it in TWRP first. Nothing changed"
# the modem works on copies of its EFS; the real partitions are only read here
mkdir -p /data/vendor/uranus_mdm
for n in m9kefs1 m9kefs2 m9kefs3; do
  [ -s /data/vendor/uranus_mdm/$n ] && continue
  [ -e "$BY/$n" ] || die "$n not found. Nothing changed"
  cat "$BY/$n" > /data/vendor/uranus_mdm/$n
  cmp "$BY/$n" /data/vendor/uranus_mdm/$n >/dev/null 2>&1 || { : > /data/vendor/uranus_mdm/$n; die "copy of $n failed. Nothing changed"; }
  chown 1000:1001 /data/vendor/uranus_mdm/$n; chmod 660 /data/vendor/uranus_mdm/$n
done
chown 1000:1001 /data/vendor/uranus_mdm; chmod 770 /data/vendor/uranus_mdm
'''
BACKUP = r'''mkdir -p $BK
cat $W/old.img > $BK/boot_$CUR.img
sync
[ "$(md $BK/boot_$CUR.img)" = "$CUR" ] || die "boot backup to storage failed. Nothing changed"
ui_print "Old kernel saved in /sdcard/UranusOS_boot_backup"
dirs || { [ $KEEP = 1 ] || nodirs; die "create folder failed. Nothing changed"; }
ui_print "Writing files..."
'''
# boot images UranusOS has used on SM-G9250: public 1.2/1.3, sleep fix, V1.3 tests, modem off, modem tests
KNOWN = """aab670a105630d52d6e8cf607904fe76 873dd228fbc006563da5ad4986376be5 4b5b04c234222f2d784ab5d976e77752 c2edaec006eb0c36c9637391c7f0def1 4694387e19ac5b25750e40158c515ca9 d32a09075701939dbcaf092bddef3d31 3721ee2bf8a677d3a13c0bf7364a4e8b 31afe4576acab8c07193b600fdbd6a2a bb61156b41bfd7b1e848383399f2b062 46491138cc2730baa3915c8d7b74ad64"""
# left over from the test packages: file, md5, label like
OLD = [("S", "system/bin/uranus_qmuxd_query", "af26841b67a7abb33e8c0c2d541513c6", "system/bin/monkey"), ("S", "system/bin/uranus_mdm_query", "1ae86286859201566c18788d3ae407a0", "system/bin/monkey"),
       ("S", "system/etc/init/zz_uranus_mdmtest.rc", "81e12d7fab7dbb8b28e2b9828d924fa4", "system/etc/init/servicemanager.rc"), ("S", "system/etc/init/zz_uranus_qmitest.rc", "35956ea39f34384be8f9131d8f9e890d", "system/etc/init/servicemanager.rc"),
       ("V", "bin/uranus_ril_loadtest", "56565807a15d0218d10e61b9845c1f85", "bin/applypatch"), ("V", "etc/init/zz_uranus_riltest.rc", "9ceee7892baee320b60c8cea36cc1c02", "etc/init/init.vendor.rilcommon.rc")]
# versions of our own files installed by the test packages
TEST = {"etc/ueventd.rc": "b553d969ead38d62da6637f36229684e", "etc/init/init.vendor.rilchip.rc": "82bb493bf45815f16624c85c635c6c5f", "etc/init/zz_uranus_modem.rc": ("e2546b8c59adf8d40dae59eba9dfbe8f", "4c01cb6f5d7a04d73083fe199ea8f893"),
        "etc/init/zz_uranus_vowifi.rc": "d176c914e0723199ef935d291905ec94", "bin/uranus_modem.sh": ("e9c0716e099688d512e081f21a8eca6e", "473139441b73c98f2402831ecebe15fd"), "bin/hw/uranus_rild": "60da14b960381d7ccf8ccbf36292ecd6"}
# call sound fix: wrong register in audio_route_update_path crashes the audio service when a call changes or ends its sound path.
# partition, file, md5 in the ROM, md5 fixed, label like, offset, bytes in the ROM, bytes fixed
AUDIO = ("V", "lib/vndk/libaudioroute.so", "12d0239d7ab781407c03ff9df1b4ecde", "cdd03b4480a19e74337601aa66fba853", "lib/vndk/libtinyalsa.so", 0x262e, bytes.fromhex("c8ebc8"), bytes.fromhex("c1ebc1"))
def test(d): v = TEST.get(d, ()); return [v] if isinstance(v, str) else list(v)
def main(rom, boot, off, outdir):
    rom = rom.rstrip("/") + "/"; ro = lambda n: rd(rom + n); pk = lambda n: rd(R + "src/pkg/" + n); bi = lambda n: rd(R + "prebuilt/" + n)
    fd, t = tempfile.mkstemp(); os.write(fd, ro("mixer_paths_0.xml")); os.close(fd)
    subprocess.run(["patch", "-s", t, R + "src/pkg/mixer_paths_0.patch"], check=True); mixer = rd(t); os.unlink(t)
    if os.path.exists(t + ".orig"): os.unlink(t + ".orig")
    need(md(mixer) == "e2bf83cfe19c1ad0531e79a3aaea9d34", "mixer_paths_0.xml of the ROM is a different version")
    RC, INI = "etc/init/zz_s6_perf.rc", "system/etc/init/servicemanager.rc"
    # partition, target, content in the ROM or None, new content or None, file whose label a new file gets
    F = [("V", "lib64/android.hardware." + n + ".so", None, ro("android.hardware." + n + ".so"), "lib64/libril_sem.so") for n in ("radio@1.3", "radio@1.4", "radio.config@1.0", "radio.config@1.1", "radio.config@1.2", "radio.deprecated@1.0")]
    F += [("V", "lib64/uranus_ril/" + n, None, bi(n), "lib64/libsec-ril.so") for n in ("libril.so", "libperipheral_client.so")]
    F += [("V", "bin/hw/uranus_rild", None, bi("uranus_rild"), "bin/hw/rild"), ("V", "bin/uranus_callsound", None, bi("uranus_callsound"), "bin/applypatch"), ("V", "bin/uranus_audiowarm", None, bi("uranus_audiowarm"), "bin/applypatch"),
          ("V", "bin/uranus_modem.sh", None, pk("uranus_modem.sh"), "bin/applypatch"), ("S", "system/bin/uranus_voicedomain", None, bi("uranus_voicedomain"), "system/bin/monkey"),
          ("V", "etc/vintf/manifest/uranus_radio_g9250.xml", None, pk("uranus_radio_g9250.xml"), "etc/vintf/manifest/power-samsung.xml"),
          ("V", "etc/ueventd.rc", ro("ueventd.rc"), ro("ueventd.rc") + pk("ueventd.rc"), RC), ("V", "etc/mixer_paths_0.xml", ro("mixer_paths_0.xml"), mixer, RC),
          ("S", "product/overlay/S6WifiOnlyOverlay.apk", ro("S6WifiOnlyOverlay.apk"), None, "product/overlay/CaptivePortalLoginFrameworkOverlay.apk"),
          ("V", "etc/s6_airplane.sh", ro("s6_airplane.sh"), None, RC), ("V", "etc/init/zz_s6_airplane.rc", ro("zz_s6_airplane.rc"), None, RC),
          ("S", "system/etc/init/zz_uranus_mdm.rc", None, pk("zz_uranus_mdm.rc"), INI), ("S", "system/etc/init/zz_uranus_qmux.rc", None, pk("zz_uranus_qmux.rc"), INI),
          ("V", "etc/init/zz_uranus_modem.rc", None, pk("zz_uranus_modem.rc"), RC), ("V", "etc/init/zz_uranus_vowifi.rc", None, pk("zz_uranus_vowifi.rc"), RC),
          ("V", "etc/init/init.vendor.rilchip.rc", ro("init.vendor.rilchip.rc"), pk("init.vendor.rilchip.rc"), RC)]
    stock = [l.split() for l in open(R + "tools/stock_files.txt") if l.strip() and l[0] != "#"]; need(len(stock) == 45, "stock_files.txt")
    img, offi = rd(boot), rd(off); need(len(img) == len(offi) == 28 * 2**20 and img != offi, "boot images")
    ok = "|".join(dict.fromkeys(KNOWN.split() + [md(offi), md(img)]))
    h = lambda b: "-" if b is None else md(b)
    def rows(rev):
        A = [("s%02d" % i, p, d, m if rev else "-", "-" if rev else m, l, None) for i, (_, p, d, m, l) in enumerate(stock)]
        B = []
        for i, (p, d, o, n, l) in enumerate(F):
            old = [h(o)] + test(d)
            if rev: frm, to, dat = list(dict.fromkeys([h(n)] + test(d) + ["-"] * (n is None))), h(o), o
            else: frm, to, dat = old, h(n), n
            B.append(("f%02d" % i, p, d, "|".join(frm), to, l, dat))
        p, d, o, n, l = AUDIO[:5]; B.append(("p00", p, d, n if rev else o, o if rev else n, l, None))
        C = [("x%02d" % i, p, d, m, "-", l, None) for i, (p, d, m, l) in enumerate(OLD)]
        return C + A + B if not rev else C + B[::-1] + A[::-1]
    def build(name, title, done, rev):
        rw = rows(rev); im = offi if rev else img; lst = ("\n".join(" ".join(r[:6]) for r in rw) + "\n").encode()
        s = SH
        for a, b in (("@PRE@", '[ $TODO = 0 ] && { nodirs; cleanup; ui_print "Already done, nothing changed."; exit 0; }\n' if rev else PRE), ("@BACKUP@", "" if rev else BACKUP), ("@POST@", "nodirs\n" if rev else ""),
                     ("@BYTES@", "".join("\\%03o" % x for x in AUDIO[6 if rev else 7])), ("@SEEK@", str(AUDIO[5])), ("@TITLE@", title), ("@DONE@", "\n".join('ui_print "%s"' % x for x in done)), ("@LIST@", md(lst)), ("@PAY@", md(im)), ("@OK@", ok)): s = s.replace(a, b)
        need("\r" not in s and not __import__("re").search(r"@[A-Z]+@", s), "template"); subprocess.run(["sh", "-n"], input=s.encode(), check=True)
        out = os.path.join(outdir, name)
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            def add(n, b): i = zipfile.ZipInfo(n, (2026, 12, 29, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, b)
            add("META-INF/com/google/android/update-binary", s); add("META-INF/com/google/android/updater-script", "#dummy\n"); add("payload/list", lst); add("payload/boot.img", im)
            for r in rw:
                if r[6] is not None: need(md(r[6]) == r[4], r[2]); add("payload/" + r[0], r[6])
            add("LICENSE", rd(R + "LICENSE"))
            add("NOTICE.txt", rd(R + "docs/NOTICE.txt"))
        need(zipfile.ZipFile(out).testzip() is None, "zip"); print(name, os.path.getsize(out), md(rd(out)))
    build("OneUI9.0_Mdm9635M_Patch.zip", "UranusOS One UI 9: Qualcomm MDM9635M modem for SM-G9250, v1.1", ["Done. Reboot, then turn airplane mode off.", "The first start of the modem takes about one minute.", "Always power off before you insert or remove the SIM card."], False)
    build("OneUI9.0_Mdm9635M_Patch_Revert.zip", "Remove the Qualcomm MDM9635M modem patch (SM-G9250), v1.1", ["Done. The modem is off again. Reboot."], True)
if __name__ == "__main__":
    if len(sys.argv) != 5: raise SystemExit(__doc__)
    main(*sys.argv[1:])
