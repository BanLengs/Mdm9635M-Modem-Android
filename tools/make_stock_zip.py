#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Take the Qualcomm modem files out of YOUR OWN stock firmware of SM-G9250 and pack them for OneUI9.0_Mdm9635M_Patch.zip.
  python3 make_stock_zip.py AP_G9250ZTS2ERC1_....tar.md5 [OneUI9.0_Mdm9635M_Stock.zip]
Nothing is written to the phone or changed in the firmware file. The result contains Samsung and Qualcomm files: keep it for yourself."""
import sys, os, hashlib, zipfile, tarfile, stat
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ap_extract import Sparse, Ext4
def main(ap, out="OneUI9.0_Mdm9635M_Stock.zip"):
    here = os.path.dirname(os.path.abspath(__file__))
    rows = [l.split() for l in open(os.path.join(here, "stock_files.txt")) if l.strip() and l[0] != "#"]
    try: m = tarfile.open(ap, "r:").getmember("system.img")
    except (tarfile.TarError, KeyError): raise SystemExit("STOP: no system.img in this file. Use the AP_... file of the firmware")
    bad, data = 0, {}
    with open(ap, "rb") as f:
        fs = Ext4(Sparse(f, m.offset_data))
        for src, part, dst, md5, _ in rows:
            if src not in data:
                try:
                    _, ino = fs.lookup(src); data[src] = fs.read_file(ino) if stat.S_ISREG(ino["mode"]) else None
                except FileNotFoundError: data[src] = None
            b = data[src]
            if b is None: print("MISSING", src); bad += 1
            elif hashlib.md5(b).hexdigest() != md5: print("DIFFERENT VERSION", src); bad += 1
            else: print("ok", src)
    if bad: raise SystemExit("STOP: %d files do not match. Only the firmware G9250ZTS2ERC1 has been tested. Nothing written" % bad)
    with zipfile.ZipFile(out, "w") as z:
        for src, part, dst, _, _ in rows:
            i = zipfile.ZipInfo("stock/%s/%s" % (part, dst), (2018, 3, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, data[src])
    print("done:", out, os.path.getsize(out), "bytes,", len(rows), "files")
if __name__ == "__main__":
    if len(sys.argv) not in (2, 3): raise SystemExit(__doc__)
    main(*sys.argv[1:])
