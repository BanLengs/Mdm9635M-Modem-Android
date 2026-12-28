# Device tree (DTS): which one we use and what we changed

[中文](DEVICE_TREE.zh-TW.md)

The device tree tells the kernel how the display, sensors and modem are connected. This page describes the one in the SM-G9250 package, for developers who want to port this to another model.

## Which one

**It was not compiled again from a `.dts` in the source.** We take the compiled device tree (DTB) that is already in the G9250 `boot.img` of UranusOS, and [`tools/make_boot.py`](../tools/make_boot.py) changes the modem parts.

Its name is `Samsung ZERO-F LTE USA rev06 board based on Exynos7420(EVT1), mPOP` (`hw_rev` 10–11). The name says US Galaxy S6, but this is the one our SM-G9250 boots with and was tested with.

## What we changed

### 1. Four nodes switched on

| Node | Property | Value |
|---|---|---|
| `/qcom,mdm1` | `compatible` | `qcom,ext-mdm9x35` |
| `/mdmpm_pdata` | `compatible` | `qcom,mdm-hsic-pm` |
| `/qcom,mhi` | `compatible` | `qcom,msm_pcie` |
| `/pcie0@155C0000` | `status` | `okay` |

Our power-saving boot image renames the first three to `xcom,…` and sets `pcie0` to `fail` so that the drivers do not load. That has to be undone.

### 2. Modem pins no longer claimed by the pin controller

In `/pinctrl@14870000`:

| Pins | Needed by | Removed from `initial-state` | Removed from `sleep-state` |
|---|---|---|---|
| `gpv6-1`, `gph1-2`, `gph1-3` | PCIe | yes | yes |
| `gpf2-1`, `gpf2-3` | `qcom,mdm1` | yes | no |

While the pin controller holds these pins, PCIe cannot be reset and **the modem is lost after the first suspend**. The kernel log shows:

```
pin gpv6-1 already requested by 14870000.pinctrl; cannot claim for 10ee0000.pcie0
```

The stock G9250 device trees do not have these entries. `gpf5-0` and `gpf0-4`, added by our "modem off" image, are also removed from `initial-state` if present.

### 3. Sleep values back to stock

| Pin in `sleep-state` | Property | Before | After |
|---|---|---|---|
| `gpf2-1` | `samsung,pin-con-pdn` | 2 | 3 |
| `gpf0-4` | `samsung,pin-pud-pdn` | 0 | 3 |

## DTS files in the kernel source

In `arch/arm64/boot/dts/` of the [kernel source](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m):

| File | Notes |
|---|---|
| `G92X_00P.dts` | **Do not use it on Qualcomm models.** It has the same name and `hw_rev` as the one above, but includes `G92X_modem.dtsi`, which describes the Samsung SS333 modem. There is no `qcom,mdm1` |
| `G92X_universal.dts` | for models with the Samsung Shannon modem |
| `exynos7420-zerolte_modem-mdm9x35.dtsi` | Qualcomm modem nodes of the S6 / S6 edge, useful for comparison |

## Porting to another Qualcomm model

1. Start from **the device tree of that phone**, not from the `boot.img` of the G9250.
2. Check that it contains `qcom,ext-mdm9x35`.
3. Go through the three parts above and check every node and pin. Pins can differ between models, so do not just copy ours.
4. `make_boot.py` only accepts a `boot.img` with exactly one device tree. Stock images usually have several (the stock G9250 has `ZERO LTE CHN TW` rev00, rev06 and rev07), so the tool has to be changed first.

We have not tested any model other than the SM-G9250.

## Reading a device tree

Take the device trees out of a `boot.img` and turn them into text (needs `device-tree-compiler`):

```bash
python3 - boot.img <<'EOF'
import struct, sys
d = open(sys.argv[1], "rb").read(); i = n = 0
while (i := d.find(b"\xd0\x0d\xfe\xed", i)) >= 0:
    size = struct.unpack(">I", d[i+4:i+8])[0]
    if 4096 < size <= len(d) - i:
        open("dt%d.dtb" % n, "wb").write(d[i:i+size]); print("dt%d.dtb" % n, size); n += 1
    i += 4
EOF
```

```bash
dtc -I dtb -O dts -o dt0.dts dt0.dtb
```

The resulting `.dts` has no original labels or comments. It is good for reading and comparing.
