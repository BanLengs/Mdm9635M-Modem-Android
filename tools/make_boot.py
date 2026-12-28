#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build the G9250 boot image with the Qualcomm modem switched on.
  python3 make_boot.py ROM_boot.img Image OUT_boot.img
ROM_boot.img is the boot image of the ROM (its ramdisk and device tree are kept), Image is the kernel built with uranus_mdm9635m.patch.
Needs fdtget and fdtput (package device-tree-compiler)."""
import sys, os, re, struct, hashlib, subprocess, tempfile
SIZE = 28 * 2**20          # size of the BOOT partition of SM-G9250
def need(c, m):
    if not c: raise SystemExit("STOP: " + m)
def main(base, image, out):
    old, nk = open(base, "rb").read(), open(image, "rb").read()
    need(old[:8] == b"ANDROID!", "not a boot image")
    ks, _, rs, _, ss, _, _, pg, dt = struct.unpack("<9I", old[8:44])
    P = lambda n: (n + pg - 1) // pg * pg
    r = old[pg+P(ks):pg+P(ks)+rs]; K = old[pg:pg+ks]; o = pg+P(ks)+P(rs)+P(ss); t = old[o:o+dt]
    need(ss == 0, "second stage image not supported")
    # Samsung DTBH table with exactly one device tree, at 2048, 0x2e000 bytes reserved
    need(t[:4] == b"DTBH" and struct.unpack("<2I", t[4:12]) == (2, 1) and struct.unpack("<2I", t[32:40]) == (0x800, 0x2e000), "not the G9250 device tree table")
    sz = struct.unpack(">I", t[2052:2056])[0]; need(t[2048:2052] == b"\xd0\x0d\xfe\xed" and not any(t[2048+sz:]), "device tree")
    need(re.search(rb"Linux version 3\.10[^\n]*", nk), "Image is not a 3.10 kernel")
    need(b"uranus-mdm: MHI start failed" in nk, "Image was built without the modem patch")
    need(b"kernelsu" not in nk.lower(), "Image contains KernelSU; build it with CONFIG_KSU off")
    fd, f = tempfile.mkstemp(suffix=".dtb"); os.write(fd, t[2048:2048+sz]); os.close(fd)
    get = lambda *a: subprocess.run(["fdtget", *a], capture_output=True, text=True).stdout.strip()
    put = lambda *a: subprocess.run(["fdtput", *a], check=True)
    # 1. switch the modem nodes on (some boot images rename them to save power)
    for n, p, v in (("/qcom,mdm1", "compatible", "qcom,ext-mdm9x35"), ("/mdmpm_pdata", "compatible", "qcom,mdm-hsic-pm"), ("/qcom,mhi", "compatible", "qcom,msm_pcie"), ("/pcie0@155C0000", "status", "okay")):
        cur = get(f, n, p); need(cur, "node %s not found, this is not a Qualcomm S6 device tree" % n)
        if cur != v:
            need(len(cur) == len(v), "unexpected %s %s = %s" % (n, p, cur)); put("-t", "s", f, n, p, v)
        need(get(f, n, p) == v, n)
    # 2. pins that belong to the modem must not be claimed by the pin controller itself (stock does not do it either).
    #    With them claimed the PCIe link cannot be reset, and the modem is lost after the first suspend.
    PC = "/pinctrl@14870000/"
    for st, n in [("initial-state", p) for p in ("gpv6-1", "gph1-2", "gph1-3", "gpf2-1", "gpf2-3", "gpf5-0", "gpf0-4")] + [("sleep-state", p) for p in ("gpv6-1", "gph1-2", "gph1-3")]:
        if get("-p", f, PC + st + "/" + n): put("-r", f, PC + st + "/" + n)
        need(not get("-p", f, PC + st + "/" + n), "pin " + n)
    # 3. sleep values of the stock firmware
    for n, k in (("gpf2-1", "samsung,pin-con-pdn"), ("gpf0-4", "samsung,pin-pud-pdn")):
        need(get(f, PC + "sleep-state/" + n, k), "sleep " + n); put("-t", "i", f, PC + "sleep-state/" + n, k, "3")
    nd = open(f, "rb").read(); os.unlink(f); nd = nd[:struct.unpack(">I", nd[4:8])[0]]; need(len(nd) <= 0x2e000, "device tree too large")
    nt = t[:2048] + nd; nt += b"\0" * (len(t) - len(nt)); need(len(nt) == len(t), "device tree size")
    def ident(*parts):
        s = hashlib.sha1()
        for x in parts: s.update(x); s.update(struct.pack("<I", len(x)))
        return s.digest()
    need(old[576:596] == ident(K, r, b"", t), "header checksum method")
    h = bytearray(old[:pg]); h[576:608] = ident(nk, r, b"", nt) + b"\0" * 12; h[8:12] = struct.pack("<I", len(nk))
    pad = lambda b: b + b"\0" * (P(len(b)) - len(b))
    new = bytes(h) + pad(nk) + pad(r) + nt
    tail = old[o+len(t):].rstrip(b"\0"); need(tail.lstrip(b"\0") in (b"", b"SEANDROIDENFORCE"), "unknown data behind the device tree")
    new += tail; need(len(new) <= SIZE, "image too large"); new += b"\0" * (SIZE - len(new))
    open(out, "wb").write(new); print(out, "md5", hashlib.md5(new).hexdigest())
if __name__ == "__main__":
    if len(sys.argv) != 4: raise SystemExit(__doc__)
    main(*sys.argv[1:])
