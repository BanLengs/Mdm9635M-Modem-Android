# Trying this on AOSP-based systems

[繁體中文](AOSP.zh-TW.md)

This page is for any **custom system based on AOSP**, for example LineageOS, crDroid, Pixel-style ROMs or your own AOSP build. It is not limited to one of them or to one Android version. The low-level work is the same; the differences are mainly the Android version and the changes each system makes.

We would like this project to support AOSP as well. Developers are welcome to port and test it.

**We have not tested any AOSP-based system.** These are research directions based on what the programs depend on, without any guarantee.

## First: VoLTE and Wi-Fi calling were repaired on top of One UI 9

VoLTE and Wi-Fi calling in this project use **Samsung's own IMS**, which is part of One UI 9:

- `com.sec.imsservice`: VoLTE login and calls.
- `com.sec.epdg` and `eris`: the encrypted tunnel for Wi-Fi calling.
- `libril_sem.so`, `ISehRadio`: Samsung's own radio interface.

We repaired the part between these programs and the old Qualcomm modem. AOSP-based systems do not have them, so **the flash package cannot simply be installed there**.

## What can be reused

| Part | Files | On AOSP |
|---|---|---|
| Kernel: modem, MHI, PCIe, suspend | [kernel source](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m), `kernel/uranus_mdm9635m.patch` | useful with the same 3.10 kernel; the system has to run on this old kernel |
| Modem start, EFS copies | `src/pkg/zz_uranus_mdm.rc`, `uranus_modem.sh` | service files and SELinux rules must be adapted |
| QMI channel | `src/pkg/zz_uranus_qmux.rc`, `src/qmi/` | use the query programs to see whether the modem answers |
| Protection (no EFS writes, no modem reset) | `src/adapt/guard.inc` | **please keep it** |
| Data layouts of the old RIL | `src/adapt/conv.c` | the stock side can be reused, the system side must be rewritten |
| Call sound (CSD) | `src/adapt/callsound.c` | the modem side can be reused; connect it to your audio HAL |
| VoLTE preferred setting | `src/adapt/voicedomain.c` | can be reused |

## Suggested order

1. **Modem online:** `/sys/bus/msm_subsys/devices/subsys0/state` must say `ONLINE` and stay that way after suspend.
2. **QMI:** read the modem version with `src/qmi/qmuxd_query.c`.
3. **Load the stock RIL** with `src/ril/loadtest.c`, not connected to Android yet.
4. **Connect Android telephony:** start from AOSP's `hardware/ril` or write an AIDL radio service, and replace the system side of `conv.c` with the AOSP layouts. Go through SIM, registration, signal, SMS and data in this order.
5. **Calls:** GSM / 3G calls need no IMS, but your area must still have a 2G / 3G network.
6. **VoLTE:** see below.
7. **Wi-Fi calling:** last.

## Can it be used on versions other than Android 17?

In principle yes, but **we have only fully tested Android 17 (One UI 9)**:

- **Kernel, modem start, QMI:** not tied to Android 17, but the system has to run on this 3.10 kernel.
- **Telephony adapter:** depends on the Android version, see the table below. The compiled `uranus_rild` is written for the data layouts of One UI 9. Do not use it on another version as it is; check the layouts and build it again.
- **Other One UI versions:** they also have Samsung's radio interface and IMS, so they may be closer than AOSP. The versions differ, though, and so may the layouts, so check each one.

## Radio interface by Android version

| Android version | Interface used by the system | What to do |
|---|---|---|
| 7 and older | `rild` loads the RIL directly | closest in age to the stock RIL, probably the fewest layout differences, but still check them |
| 8 to 12 | HIDL `IRadio` 1.0 to 1.6 | use `hardware/ril` of that version and convert the layouts |
| 13 and newer | AIDL `android.hardware.radio.*` | write an AIDL service, or check whether the system still accepts HIDL |

This project connects to the HIDL 1.4 shell of One UI 9. Newer Android versions also expect more from the kernel, so first make sure that the system boots properly on kernel 3.10.

## VoLTE

AOSP only contains the IMS interfaces, **not a ready-to-use VoLTE program**. Possible directions:

- **Write or port an `ImsService`:** the interface is described in the [Android documentation](https://source.android.com/docs/core/connect/ims), and AOSP has an `ImsTestService` for testing.
- **Port Samsung's IMS:** the author of [android_samsung_imsservice](https://github.com/jameskdev/android_samsung_imsservice) got VoLTE working on LineageOS 18.1 for the Galaxy A21s. That phone has different hardware, so take it as a reference only, and check the license of Samsung's programs yourself.
- **Qualcomm's IMS probably does not fit:** the 32 QMI services listed by this modem do not include the IMS services IMSS, IMSP and IMSA.

In every case the RIL has to provide the following (the blocks we removed, see section 7 of the [development log](DEVELOPMENT.en.md)):

- Tell the system that the network supports VoLTE (VoPS).
- A separate IMS connection including the server address (P-CSCF). The stock RIL only asks for it with connection type 2.
- SIM authentication (request 125).
- Information about the current cell (request 109).
- Call sound through the CSD service of the modem, with 16000 Hz in both directions.

## Wi-Fi calling

- AOSP has its own [Iwlan](https://android.googlesource.com/platform/packages/services/Iwlan) service, which can build the encrypted tunnel to the carrier without Samsung's `com.sec.epdg`. It still needs a working `ImsService`.
- The kernel needs IPsec (XFRM, ESP) and tunnel interfaces. Kernel 3.10 is very old, and the network programs of new Android versions may use features it does not have; we ran into `NETLINK_EXT_ACK`.
- In airplane mode the RIL should answer "not registered" instead of an error.

## Reporting test results

Please report in GitHub Issues. Both successes and failures help. Include:

- The full phone model, the system name and Android version, and the kernel you use.
- Which step of "Suggested order" above you reached and where it stopped.
- The related logs. Before you post them, remove phone numbers, IMEI, IMSI, message contents and cell IDs.

## Another starting point

- [samsungexynos7420](https://github.com/samsungexynos7420): community device files for Exynos 7420, mainly for LineageOS; other AOSP-based systems can usually adapt them. We have not tested them and did not check whether they support models with the Qualcomm modem.

Back up `m9kefs1` to `m9kefs3` and EFS before you start. **Never call an emergency number for testing.**
