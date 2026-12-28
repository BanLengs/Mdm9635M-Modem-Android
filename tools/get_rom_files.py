#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Take the original ROM files that make_patch.py needs out of the finished packages.
  python3 get_rom_files.py OneUI9.0_Mdm9635M_Patch.zip OneUI9.0_Mdm9635M_Patch_Revert.zip rom"""
import sys, os, hashlib, zipfile
def main(patch, revert, out):
    os.makedirs(out, exist_ok=True)
    def take(z, keep, boot):
        z = zipfile.ZipFile(z)
        for l in z.read("payload/list").decode().split("\n"):
            if l:
                n, part, dst, _, md5, _ = l.split()
                if n[0] == "f" and md5 != "-" and keep(dst):
                    b = z.read("payload/" + n)
                    if hashlib.md5(b).hexdigest() != md5: raise SystemExit("STOP: damaged " + dst)
                    open(os.path.join(out, os.path.basename(dst)), "wb").write(b); print("ok", os.path.basename(dst))
        open(os.path.join(out, boot), "wb").write(z.read("payload/boot.img")); print("ok", boot)
    take(patch, lambda d: "/android.hardware." in d, "boot_patch.img")
    take(revert, lambda d: True, "boot_modemoff.img")
if __name__ == "__main__":
    if len(sys.argv) != 4: raise SystemExit(__doc__)
    main(*sys.argv[1:])
