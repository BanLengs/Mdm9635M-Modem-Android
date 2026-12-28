# Development log: running the Qualcomm MDM9635M modem on One UI 9 (Android 17)

[繁體中文](DEVELOPMENT.zh-TW.md) | [Detailed log in order of time](DEVELOPMENT_LOG.en.md)

- Device: Galaxy S6 edge SM-G9250 (Exynos 7420 with an external Qualcomm MDM9635M / MDM9x35 modem)
- System: UranusOS (One UI 9, Android 17)
- Kernel: CometKernel V1.3 by garrett20090 + Qualcomm modem support added by BanLeng (Linux 3.10.108)
- Period: 2026-11-17 to 2026-12-29
- **Except for the SM-G9208 in the v1.1 section, every result on real hardware comes from one single G9250 with one carrier in Taiwan.** Anything untested is marked.

## 1. Result

| Feature | Result |
|---|---|
| Modem boot, automatic start after boot | ✅ online in about 10 seconds |
| SIM card, IMEI, baseband version | ✅ |
| 4G registration, carrier name, signal bars | ✅ |
| Mobile data (IPv4 and IPv6 together) | ✅ short tests |
| Receiving SMS | ✅ |
| Sending SMS | ✅ |
| VoLTE calls in and out, sound both ways | ✅ earpiece and loudspeaker |
| Wi-Fi calling | ✅ incoming call with sound; outgoing call rings |
| Modem survives suspend | ✅ |
| Restarting only the modem while the phone is on | ✅ 3 times in a row within one boot |
| IPv4-only or IPv6-only mobile data | 🧪 not tested |
| GSM / 3G calls | 🧪 written, no network to test, not guaranteed to work |
| CDMA calls and SMS | 🧪 written, no network to test, not guaranteed to work |
| Emergency calls | 🧪 connected but never tested, **do not rely on them** |
| Handover from VoLTE to 3G during a call, USSD, call forwarding | ❌ not done |

## 2. Overview

```
Android 17 telephony, Samsung IMS (VoLTE / Wi-Fi calling)
      │ HIDL: IRadio 1.4, ISehRadio 2.2
libril_sem.so            radio shell of the ROM
      │
uranus_rild              this project: conversion, allow list, protection
      │
libsec-ril.so            stock Qualcomm RIL from Android 7
      │ QMI
qmuxd                    stock, lets several programs share the QMI channel
      │ /dev/mhi_pipe_14
MHI / PCIe drivers       kernel, modified
      │
MDM9635M modem

Call sound: audio HAL → uranus_rild → uranus_callsound → stock libcsd-client.so → CSD service of the modem
```

The modem stores no firmware of its own. The phone sends it at every boot:

1. The kernel releases the reset line and the modem enters its first boot loader.
2. The stock `mdm_helper` uses `ks` to send the firmware over HSIC (chip-to-chip USB).
3. The modem reports ready, the PCIe link comes up and MHI creates the data channels.
4. HSIC reconnects in normal mode.
5. The state becomes `ONLINE`. Then `qmuxd`, the voice setting and the sound helper start.

## 3. Kernel

### 3.1 Crash while the data link was created

**Symptom:** after the firmware was sent and the modem was ready, the kernel crashed while starting MHI. Without PCIe the modem restarted by itself after about 11 seconds.

**Cause:** the modem can only read memory between `0x40000000` and `0x7E800000`, but the kernel could place the buffers outside of it. After the failed allocation the code went on with a null pointer. The G9250 configuration has `CONFIG_ZONE_DMA=y` but no size; the Note 5 configuration in the same source has one.

**Fix:**

```
CONFIG_ZONE_DMA_ALLOW_CUSTOM_SIZE=y
CONFIG_ZONE_DMA_SIZE_MBYTES=512
```

In addition, MHI stops cleanly when its start fails, a wrong argument in the memory release was corrected, and modem errors are only logged (prefix `uranus-mdm:`) instead of taking the whole phone down.

**Result:** the modem came online on One UI 9 for the first time, in about 7 seconds.

### 3.2 Modem lost after suspend

**Symptom:** after the phone had been idle for a while the modem was gone and only a reboot brought it back.

**Wrong turn:** when it survived seven or eight minutes we first thought it was fine. The log showed that the phone had never suspended in that time. **Check `/sys/kernel/debug/suspend_stats` when you test suspend; a modem that stays online proves nothing by itself.**

**Cause:** the kernel log said:

```
pin gpv6-1 already requested by 14870000.pinctrl; cannot claim for 10ee0000.pcie0
```

In the CometKernel device tree the pin controller claims five modem pins at boot (`gpv6-1`, `gph1-2`, `gph1-3`, `gpf2-1`, `gpf2-3`). The stock tree does not. The first link-up does not need to reset these pins, so it works. After suspend the PCIe link has to be reset, the pins are not available, the link stays down, the kernel restarts the modem, and the restart hits the same error.

**Fix:** a device tree change only. The five pins and the related sleep settings are back to the stock state (done by `tools/make_boot.py`).

**Result:** the modem stayed online through 8 suspends.

#### Restarting only the modem

Switching the modem off and on within the same boot used to fail too. We first thought it had the same cause as the loss after suspend. A test showed that it did not; there were three other problems:

| Problem | Fix |
|---|---|
| When the modem is switched off, the kernel disables the `cp2ap_wake` and PCIe interrupts and never enables them again, so PCIe cannot connect on the second start | new `exynos_pcie_enable_irq`, called in `esoc-mdm-4x.c` before the modem is switched on |
| The adapter loaded the stock RIL only once per boot | it ends itself when the modem goes offline, init starts it again, and it loads the RIL when the modem is back |
| If nobody has `/dev/mhi_pipe_14` open when the modem is switched off, the kernel keeps an outdated reset mark; the new `qmuxd` reads it and thinks the connection is lost again | `mhi_uci.c` drops an uncollected mark once the modem is back |

The command is `setprop debug.uranus.modem restart`. It worked 3 times in a row within one boot: the SIM card and 4G were back after about 28 to 34 seconds, and VoLTE logged in again. A call after that was clear on both earpiece and loudspeaker. If the modem fails by itself, it is not restarted automatically yet.

### 3.3 Packet forwarding for Wi-Fi calling

`netd` first switches on the netlink option `NETLINK_EXT_ACK` (11). Kernel 3.10 does not know it, so `netd` gave up on the forwarding rules but still reported success. `net/netlink/af_netlink.c` now accepts the option and does nothing with it.

### 3.4 Other fixes in the patch

The kernel patch also contains other fixes the G9250 needs: the wrong panel driver (no brightness control), a crash while shutting down, wrong camera time stamps after suspend, and the removal of a `MADV_WIPEONFORK` that reported success without wiping anything. KernelSU (kernel root) is switched off.

## 4. Start-up programs and EFS

- The stock `mdm_helper`, `mdm_helper_proxy` and `ks` run as `system`, **without root**. `mdm_helper_proxy` has to keep running; the modem powers off when it ends.
- The modem EFS (`m9kefs1` to `m9kefs3`) holds the IMEI. The installer only reads these partitions and copies them to `/data/vendor/uranus_mdm/`; the modem only sees the copies. The real partitions were unchanged in every comparison between tests.
- `uranus_modem.sh` starts the modem after boot. If the phone goes down twice in a row while the modem is starting, the next boot skips it.

## 5. Talking to the modem (QMI)

On the IPC channel the modem listed only 22 services, without voice, SMS or SIM. The kernel source shows that QMI is MHI channel 14. With the stock `qmuxd` and its libraries in place the modem answered and listed 32 services, including everything the RIL needs.

Modem version: `MPSS.BO.2.0.1.c3.5-00221-M9635TAARANAZM-1.102393.1` (2017-06-07).

## 6. RIL

### 6.1 Can the stock RIL still run?

The stock `libsec-ril.so` is from Android 7. The test program `loadtest.c` first loaded it without connecting it to Android.

The stock RIL can write to `/efs`, run other programs and reset the modem through `/dev/esoc-0`, so the protection came first:

- No writes to `/efs`, `/sys` or `/proc` (except the IPv6 settings of the modem's network interfaces), no access to partitions or modem control nodes, no other programs.
- System properties stay inside the process.
- QMI commands such as dialling, sending SMS or connecting data only pass while Android is asking for them.
- Long numbers, SMS contents and SIM authentication values are removed from the log.

Added: `strdup8to16`, which no longer exists in the system, and our own replacements for `libril.so` and `libperipheral_client.so`.

Three rounds of tests got this far: it started but waited for the network interface setup (`netmgr_config.xml` was missing), it read the SIM card, and it switched the radio on and registered on 4G.

### 6.2 The adapter

The One UI 9 radio shell and the stock RIL use different data layouts:

| Data | Stock | New shell |
|---|---|---|
| SIM status | 536 bytes | 440 (Samsung interface 632) |
| Signal | 14 numbers | 33 numbers |
| Registration | list of strings | structures of 1120 / 1136 bytes |
| Cells | 72 bytes each | 1128 bytes each |
| Data call answer | 64 bytes each | 831240 bytes |
| Call list | 72 bytes per call | 88 bytes per call |

`conv.c` converts them. Commands that have not been checked are answered with "not supported". The layouts come from disassembly and were checked against the real shell on the phone (546 checks). The ROM lacks 6 radio interface libraries, so the shell could not even load; the package adds them.

### 6.3 How the adapter was written

The adapter `uranus_rild` was written entirely by this project. The source is public under GPL-2.0:

| File | Content |
|---|---|
| [`src/adapt/rild.c`](../src/adapt/rild.c) | main program: loads both sides, passes requests and answers on, watches whether the modem is online |
| [`src/adapt/conv.c`](../src/adapt/conv.c), [`conv.h`](../src/adapt/conv.h) | layout conversion and the list of allowed requests |
| [`src/adapt/guard.inc`](../src/adapt/guard.inc) | protection: stops dangerous actions of the stock RIL |
| [`src/adapt/sound.inc`](../src/adapt/sound.inc), [`callsound.c`](../src/adapt/callsound.c) | call sound |
| [`src/adapt/test/`](../src/adapt/test) | pretend shell, pretend stock RIL and the tests |

It works like a translator in the middle: to the new shell it is the RIL, to the stock RIL it is Android. The comments in the source are partly in Chinese.

**Step 1: find the layouts of both sides**

Both sides exist only as compiled programs. We disassembled them and looked at which position each value is read from:

- Old layout: how the stock `libril.so` reads the data it gets from `libsec-ril.so`.
- New layout: which length the `get…Response()` functions of `libril_sem.so` check, and which positions they read.
- Both were compared to list the old and new position of every field. Android's public `ril.h` helps to identify the fields, but Samsung changed it, so it cannot simply be copied.

**Step 2: load both sides**

The new shell is loaded and registered first. Then the program waits for the modem and loads the stock RIL last. All excerpts here are simplified; see the source for the full code:

```c
void *shell = dlopen("libril_sem.so", RTLD_NOW);
RIL_register(&mine);                      /* to the new shell we are the RIL */

/* the modem is ONLINE and qmuxd is running */
void *h = dlopen("libsec-ril.so", RTLD_NOW);
old = RIL_Init(&env, argc, argv);         /* to the stock RIL we are Android */
/* requests pass only after the stock RIL has set ril.RildInit */
```

**Step 3: pass requests and answers on**

```c
static void on_request(int req, void *d, size_t n, void *t) {
    int e, o = conv_request(req, d, n, &e);   /* check it, get the stock number */
    if (!o) { done(t, e, NULL, 0); return; }  /* unknown: answer "not supported" */
    conv_args(req, d, n, &q, &od, &on);       /* arguments in the old layout */
    old->req(o, od, on, k);                   /* k remembers the request */
}
static void old_done(void *k, int e, void *r, size_t n) {
    conv_response(k->req, r, n, b, &o, &on);  /* old answer to new layout */
    done(k->t, e, o, on);
}
```

Messages the stock RIL sends by itself (signal changed, SMS received) take another path through `conv_unsol()`.

**Step 4: move field by field**

The SIM status as an example. One application takes `0x40` bytes in the old layout, `0x30` in the new one and `0x48` in the Samsung interface:

```c
static int sim(const void *r, size_t len, char *b, int seh) {
    if (!r || len < 0x218) return E_GENERIC;          /* wrong length: do not guess */
    int n = ri(r, 0x14); if (n < 0 || n > 8) return E_GENERIC;
    memcpy(b, r, 0x18);                               /* the start is the same */
    size_t st = seh ? 0x48 : 0x30;
    for (size_t i = 0; i < n; i++)
        memcpy(b + 0x18 + i * st, r + 0x18 + i * 0x40, 0x2c);
    ...
}
```

Sometimes the meaning differs, not the position. The VoLTE connection is 4098 in the new system, but the stock RIL only knows 2:

```c
q->s[1] = atoi(str(d, 1)) == 4098 ? "2" : str(d, 1);
```

The rule: if a length or value makes no sense, answer with an error instead of converting it anyway. Wrong data can crash the phone process of the system.

**Step 5: protection**

The adapter provides functions with the same names, such as `open()`, `ioctl()` and `qmi_client_send_msg_sync()`, so the calls of the stock RIL reach us first. Only the radio shell of the system is not restricted. The program decides by looking at the caller:

```c
#define SYS trusted(__builtin_return_address(0))
int open(const char *p, int fl, ...) { return do_open(p, fl, m, real, SYS); }

int uranus_qmi_ok(uint32_t s, uint32_t m, ...) {
    if (s == 3) return m != 0x33;                       /* keep the network preference */
    if (s == 9 && m == 0x20) return call_mine(1);       /* dial: only if the system asked */
    ...
}
```

**Step 6: test**

1. Computer: `tconv.c` checks the conversion, including wrong lengths and random data.
2. Computer: `flow.sh` runs the whole flow with a pretend shell and a pretend stock RIL, including a lost modem, crashes and forbidden actions.
3. Phone: `fmtcheck.cpp` hands converted data to the real `libril_sem.so` and checks what it reads. The modem can stay off.
4. Phone: add one kind of feature at a time and read the log before asking anyone to test.

**Adding a request**

1. Allow it in `conv_request()` and check its arguments.
2. Change `conv_args()` if the arguments differ, and `conv_response()` if the answer differs.
3. If it sends a new QMI command, check whether `guard.inc` blocks it, and allow only the one that is needed.
4. Add tests to `tconv.c` and the pretend stock RIL before trying it on a phone.

### 6.4 Problems on the way

- **No signal bars:** One UI only looks at Samsung's own message 11091. Our first attempt read the wrong field and still showed no bars. The level shares a number with the error rate (`error rate | level << 8`).
- **Sometimes no service:** we let requests through after a fixed 5 seconds, but the stock RIL needs 5.5 to 6.2 seconds to start. A request in between shifted its internal numbering by one and "radio on" was dropped. We now wait until it sets `ril.RildInit`. **Do not guess with a fixed delay when another program is ready.**
- **No IPv4:** the stock RIL gives an address and a gateway but no subnet size. We calculate it.

## 7. VoLTE

VoLTE and the Wi-Fi calling below were repaired on top of One UI 9, where Samsung's IMS service is part of the system. The blocks were removed one by one:

| Message | Cause | Fix |
|---|---|---|
| `VOPS_OFF` | the system was not told that the network supports VoLTE | value added to the registration state |
| `EMPTY_PCSCF` | the new system uses connection type 4098, the stock RIL only asks for the server address with type 2 | 4098 is changed to 2 |
| `NO_PANI_NO_USER_AGENT` | the login needs cell information that we could not answer yet | cell list converted (request 109) |

After that the SIM authentication succeeded and the server answered `200 OK`.

**Calls going to voicemail:** the voice domain of the modem was 0 (circuit switched only), and Taiwan has no 3G any more. `uranus_voicedomain` sets it to 3 (VoLTE preferred) after every start; the setting lasts until the modem powers off. The next 5 calls all rang. The problem had only happened now and then, so this does not prove the cause.

## 8. Call sound

1. **No sound on either side:** at first we thought the audio HAL could not reach the sound commands of the RIL. Passing them on did not help, because the Qualcomm part of the stock RIL does not implement them at all.
2. **How stock really does it:** disassembling the stock audio HAL showed that it uses Qualcomm's CSD service. `uranus_callsound` sets up the device and then starts the voice path.
3. **CSD not reachable:** the stock library switches to the kernel IPC router, which waits for rules loaded by a root program. We keep it on the QMUX channel, without root.
4. **We hear them, they do not hear us:** one missing argument at the start made the library use 8000 Hz while the phone side uses 16000 Hz.
5. **Not heard on loudspeaker:** the second microphone of the test phone gives no signal at all (maybe hardware, not proven). The main microphone is used instead.
6. **Muffled sound:** in earpiece mode the noise reduction chip used the dead second microphone as its reference. The main microphone now goes straight to the modem, with the stock gain. The user confirmed that both earpiece and loudspeaker are clear.
7. **Noise reduction settings lost in the first call:** the kernel loads the chip firmware only when the call path opens. `uranus_audiowarm` opens and closes it once before the modem starts.

## 9. Wi-Fi calling

The carrier's server accepted the SIM card from the start. All problems were on the phone:

1. Samsung's program expected an interface named `rmnet1`; ours are named `rmnet_data*`. `ril.data.intfprefix` is now set at boot.
2. Packets did not enter the encrypted tunnel, see 3.3.
3. In airplane mode the stock RIL answers questions about registration with an error, and One UI then also dropped the Wi-Fi calling registration. We now answer "not registered" instead.

After that the login took about 0.55 seconds. One incoming call was answered, with sound both ways and no lost packets.

## 10. GSM / 3G and CDMA

Added: dialling, answering, hanging up, swapping, conference, keypad tones, reason of the call end, and SMS, registration and signal for CDMA. The modem itself reports GSM, WCDMA, TD-SCDMA, LTE and CDMA 1x / EVDO, but **the supported bands were not checked and there was no network to test on**.

Tests on a computer: 266128 conversion checks and 1756 flow checks passed. This only shows that the program follows the layouts as we understand them, not that a call connects. **If you need these networks, please test and research them yourself. Never call an emergency number for testing.**

## 11. One package

Every step was developed as its own test package; in the end they were merged into one. The installer checks every file before it writes anything and puts everything back if a write fails. 82 simulated checks passed on a computer. On 2026-12-28 it was installed on the real phone: all 75 file entries were correct, the IMEI partitions were unchanged, the modem was online 9 seconds after its start, 4G and VoLTE worked, and calls in both directions were clear.

That phone already had the separate test packages. Installing directly on the public version 1.3, using stock files you extracted yourself, and the revert package have only been simulated on a computer.

### v1.1 (2026-12-29)

v1.0 lacked a sound fix: the system's `libaudioroute.so` crashes when a call changes or ends its sound path, and then the earpiece, the loudspeaker and the microphone all go silent. The G9250 used for development already had the fix from earlier work, so it was not noticed until an internal test build ran on an SM-G9208. The v1.1 installer changes 3 bytes in the phone's own copy of the file. With the same fix on the SM-G9208, 2 calls worked. The v1.1 package itself has only been simulated on a computer so far.

## 12. Open or untested

- If the SIM card is inserted or removed while the phone is on, the modem does not read it again until a reboot. Power off first.
- Overnight standby (battery use and stability), long calls, switching between Wi-Fi and 4G during a call.
- Restarting the modem automatically when it fails by itself (for now the command has to be given by hand).
- Bluetooth calls, call volume (the modem answers with error 46).
- Some SIM files are answered with error 2. The stock RIL keeps trying to open `/dev/alarm` and is refused; no effect has been seen.

## 13. Safety

- Back up `m9kefs1` to `m9kefs3` and EFS first. They are different on every phone; never use those of another one.
- Do not flash the stock `modem.bin`, CP or EFS, and never change the IMEI.
- This project was tested on the SM-G9250. Models with a Samsung modem are not supported; the same pin has a different purpose there. See the model list in the [README](../README.en.md#models).

## 14. Sources

- Kernel: CometKernel V1.3 by garrett20090 + Qualcomm modem support added by BanLeng.
- 6 radio interface libraries: from AOSP (Apache 2.0), copies taken from HalleyOS.
- Modem programs and libraries: stock firmware by Samsung / Qualcomm, not included here.
- The GitHub project `yaxiaiyuting/g9209-mdm9635` was only used as a reference, not as a base.
