# Qualcomm MDM9635M modem repair (tested on One UI 9; other Android versions and AOSP for developers to test)

[繁體中文](README.md) | **English**

Brings the Android 7 era Qualcomm modem back to life on newer Android versions, **without root**.

| System | Status |
|---|---|
| One UI 9 (UranusOS, Android 17) | ✅ tested on SM-G9250, flash package available |
| Other Android versions, other One UI versions, AOSP-based systems | 🧪 we would like to support them, but they are **not tested and there is no flash package**; developers are welcome to port and test with this source code, see the [porting page](docs/AOSP.en.md) |

| Feature | Status |
|---|---|
| 4G, signal bars, mobile data (IPv4 + IPv6) | ✅ |
| Receiving SMS | ✅ |
| Sending SMS | ✅ |
| VoLTE calls in and out, with sound | ✅ |
| Wi-Fi calling | ✅ |
| GSM / 3G, CDMA | 🧪 **Not guaranteed to work, needs testing.** We have no network to test on; if you need it, please test and research it yourself |
| Emergency calls | 🧪 never tested, **do not rely on them** |

Unless noted otherwise, every result comes from one SM-G9250 with one carrier in Taiwan. Overnight standby has not been tested yet.

> **Please update v1.0 to v1.1.** v1.0 lacks a sound fix: during calls the earpiece, the loudspeaker and the microphone may all go silent. Install v1.1 directly over v1.0, there is no need to revert first.
>
> **Power off before you insert or remove the SIM card.** If you do it while the phone is on, the card is not read and airplane mode cannot be switched until you reboot.

**VoLTE and Wi-Fi calling were repaired on top of One UI 9** and use Samsung's own IMS from that system. Custom systems based on AOSP do not have these programs, so it does not work there as it is. If you want to try, see [research directions for AOSP](docs/AOSP.en.md).

## Models

### Models with the Qualcomm MDM9635M modem

The package was tested on the SM-G9250. The other models have the same kind of modem, but a different kernel device tree, firmware and audio setup. They still have to be ported and tested, so for now the installer stops there without changing the phone.

| Series | Model | Based on |
|---|---|---|
| Galaxy S6 | SM-G9208 | SIM card, 4G and VoLTE calls tested with an internal build, **no public flash package yet** |
| Galaxy S6 | SM-G9209 | another developer's project on a real phone |
| Galaxy S6 | SM-G9200, SM-G920V, SM-G920P, SM-G920R4 | kernel source |
| Galaxy S6 (Japan) | SC-05G | kernel source |
| Galaxy S6 edge | **SM-G9250** | **✅ tested by this project** |
| Galaxy S6 edge | SM-G925V, SM-G925P, SM-G925R4 | kernel source |
| Galaxy S6 edge (Japan) | SC-04G, SCV31, 404SC | kernel source |
| Galaxy S6 edge+ | SM-G9280, SM-G928V, SM-G928P, SM-G928R4 | kernel source |
| Galaxy Note 5 | SM-N9200 | kernel source and forum users |
| Galaxy Note 5 | SM-N920V, SM-N920P, SM-N920R4 | kernel source |

"Kernel source" means that the device tree for that region in Samsung's kernel uses `modem-mdm9x35`. The source names regions, not model numbers. **We matched the models by region and carrier and did not check each one on a real phone.** The earliest Japanese board (rev00) used a Samsung modem, all later ones Qualcomm. If your model is not listed, check it yourself first.

### ❌ Not supported: models with a Samsung Shannon modem

These models have Samsung's own Shannon modem instead of a Qualcomm one. Firmware, drivers and RIL are all different. **Do not install this package on them.** The same control pin has a different purpose there.

| Series | Model |
|---|---|
| Galaxy S6 | SM-G920F, G920FD, G920I, G920S, G920K, G920L, G920T, G920A, G920W8 |
| Galaxy S6 edge | SM-G925F, G925I, G925S, G925K, G925L, G925T, G925A, G925W8 |
| Galaxy S6 edge+ | SM-G928F, G928C, G928G, G928I, G928S, G928K, G928L, G928T, G928A, G928W8, G9287, G9287C |
| Galaxy Note 5 | SM-N920C, N920CD, N920G, N920I, N920S, N920K, N920L, N920T, N920A, N920W8, **N9208** |

The names look alike, so be careful: on the Note 5 the **N9200 is Qualcomm and the N9208 is Samsung**; on the S6 both G9200 and G9208 are Qualcomm.

If you are not sure, run this in TWRP:

```bash
adb shell "ls /dev/block/platform/*/by-name | grep m9kefs"
```

`m9kefs1`, `m9kefs2` and `m9kefs3` mean a Qualcomm modem. No output should mean a Samsung modem. This only tells the kind of modem, not that the package can be installed.

## Documents

- [Tutorial: take out the stock files, install, go back, build from source](docs/TUTORIAL.en.md)
- **For developers, start here**: [how it was developed](docs/DEVELOPMENT.en.md), including how the adapter was written (section 6.3)
- [Detailed log in order of time](docs/DEVELOPMENT_LOG.en.md) with failed versions, wrong guesses and how each cause was found
- [Device tree (DTS): which one we use and what we changed](docs/DEVICE_TREE.en.md)
- [Trying this on AOSP-based systems](docs/AOSP.en.md)

## Folders

| Path | Content |
|---|---|
| `src/adapt/` | RIL adapter, call sound helper, voice setting, and tests |
| `src/ril/` | two replacement libraries, load test for the stock RIL |
| `src/qmi/` | read-only QMI query programs |
| `src/pkg/` | start-up files and small changes |
| `kernel/` | kernel changes, based on CometKernel V1.3 by garrett20090 |
| `tools/` | take out stock files, build the boot image, create the packages |
| `prebuilt/` | compiled programs with `SHA256SUMS` |

## Not included

- Stock programs and libraries by Samsung and Qualcomm. Take them out of your own firmware with `tools/make_stock_zip.py`.
- Any IMEI, EFS data or signing keys.

## Please note

- Never use it on models with a Samsung modem, see [Models](#models).
- Back up `m9kefs1` to `m9kefs3` and EFS first.
- This archive is source code and **cannot be flashed in TWRP**; the package to flash is `OneUI9.0_Mdm9635M_Patch.zip`.
- At your own risk.

## Universal kernel for the Qualcomm modem

Galaxy S6 and S6 edge models with the MDM9635M modem share one kernel source, configuration and code. The `Image` of each model differs only in the model name, but the name is written in at build time, so each model needs its own build.

- Every model still needs **its own device tree**, which describes how the display, sensors and modem are connected. Never flash the `boot.img` of the G9250 on another model.
- A power-saving kernel built from the same V1.3 source boots normally on SM-G9208. The public version with the modem has **only been tested on SM-G9250**; the SM-G9208 used an internal test build.
- Note 5 and S6 edge+ need their own build with their own configuration. Models with the Samsung modem need the Shannon build.

`build_uranus.sh` in the kernel source picks the configuration and the kernel name by model. The name holds the device model and the modem (`9x35` is the MDM9635M, `SS333` is the Samsung Shannon 333). For models with the same modem the code is the same, only the model in the name differs:

| Command | Modem | Kernel name |
|---|---|---|
| `./build_uranus.sh SM-G9250 4` | Qualcomm | `3.10.108-CometKernel-V1.3-G9250-9x35` |
| `./build_uranus.sh SM-G920F 4` | Samsung | `3.10.108-CometKernel-V1.3-G920F-SS333` |

The Shannon build has **not been tested on a phone** and is not part of this flash package.

## Credits

- Kernel: **CometKernel V1.3** by **garrett20090** + Qualcomm modem support added by **BanLeng**.
- Kernel name: **universal kernel for the Qualcomm modem**, shown on the phone as `3.10.108-CometKernel-V1.3-G9250-9x35`.
- Public V1.2 by the author: <https://github.com/garrett20090/Cometkernel-7420>. Complete V1.3 source used here (Qualcomm modem support already included): [development branch](https://github.com/BanLengs/Cometkernel-7420/tree/v1.3-mdm9635m) (currently the latest, future changes will also go here) and [fixed version v1.0](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m) (matches flash packages v1.0 and v1.1, both use the same kernel, will not change), published with permission of garrett20090.

## License

- Our own programs, tools, settings and kernel changes: **GPL-2.0** (GPL-2.0-only), full text in [LICENSE](LICENSE). You may use, change and share them; when you share them, keep the same license and provide the source code.
- The `android.hardware.radio*` libraries (in the flash package) come from AOSP, Apache 2.0.
- Stock files by Samsung and Qualcomm are not covered by this license and not included.
- Sources are listed in [NOTICE.txt](docs/NOTICE.txt).
