# Detailed development log (in order of time): the Qualcomm MDM9635M modem on One UI 9

[Edited version](DEVELOPMENT.en.md) | [繁體中文](DEVELOPMENT_LOG.zh-TW.md)

- Model: Galaxy S6 edge SM-G9250 (Exynos 7420 with an external Qualcomm MDM9635M / MDM9x35)
- System: UranusOS 1.3 (One UI 9 / Android 17), CometKernel V1.3 (Linux 3.10.108)
- Except for the last section about v1.1 (SM-G9208), tested on one G9250 with one carrier in Taiwan only

These are the original notes from the time of development, including failed versions, wrong guesses and detours. **Every section describes the situation at that time.** Statements such as "not flashed yet", "not tested yet" or "cause unknown" may have been settled in a later section. For the final results, see the progress table below and the [edited version](DEVELOPMENT.en.md). The version numbers and test packages in the text are internal ones. They were not published; everything in them went into `OneUI9.0_Mdm9635M_Patch.zip`.

## Progress

| Step | Status |
|---|---|
| 1. Firmware sent to the modem, start, automatic start | ✅ |
| 2. Data link (PCIe / MHI) | ✅ |
| 3. Talking to the modem (QMI, `qmuxd`) | ✅ |
| 4. Connection survives sleep | ✅ |
| 5. Turning it off and on again without a reboot | ✅ |
| 6. SIM card, 4G, signal bars, IMEI, baseband version | ✅ |
| 7. Sending and receiving SMS, mobile data | ✅ |
| 8. VoLTE calls in and out, with sound | ✅ |
| 9. Wi-Fi calling | ✅ |
| 10. GSM / 3G, CDMA | 🧪 written, no network to test on |

## How the modem starts

This modem does not store its own firmware. The phone sends it every time:

1. The kernel releases the reset pin and the modem enters its first boot program.
2. `mdm_helper` tells `ks` to send the firmware files one by one over HSIC (USB between chips).
3. The modem reports that it is ready (`status = 1: mdm is now ready`).
4. PCIe connects and the MHI driver sets up the data channels.
5. HSIC connects again, now in normal operating mode (8 interfaces).
6. `mdm_helper` reports that the start is complete and the state becomes `ONLINE`.
7. `qmuxd` opens MHI channel 14 (QMI). Only then can other programs talk to the modem.

`mdm_helper_proxy` has to keep running. When it exits, the modem shuts down.

## The process

### 2026-11-17: stuck at the data link on One UI 7

The firmware was sent and the modem was ready, but the kernel crashed while setting up MHI. In a version without PCIe, the modem restarted by itself after about 11 seconds.

### 2026-12-27: cause of the crash found and fixed

**Cause**: the modem can only read memory between `0x40000000` and `0x7E800000`, but the kernel could place the MHI buffers outside that range. After the allocation failed, the driver went on with a null pointer and crashed.

The G9250 configuration in the source has `CONFIG_ZONE_DMA=y` but is missing the size. Other models in the same source, such as the Note 5, have it.

**Kernel changes** (10 files, [`kernel/uranus_mdm9635m.patch`](../kernel/uranus_mdm9635m.patch)):

1. Two added settings keep the buffers in the first 512 MB:
   ```
   CONFIG_ZONE_DMA_ALLOW_CUSTOM_SIZE=y
   CONFIG_ZONE_DMA_SIZE_MBYTES=512
   ```
2. If MHI fails to start, it stops instead of using a null pointer.
3. A wrong argument was fixed where MHI memory is freed.
4. Modem errors are only logged and no longer take down the whole phone (it used to `panic`).

**System changes**:

- The stock `mdm_helper`, `mdm_helper_proxy` and `ks` run as `system`, **without root**.
- The modem only gets a copy of its EFS. The real `m9kefs1` to `m9kefs3` are not touched, to protect the IMEI.

**17:33, online for the first time**: the start took about 7 seconds, the MHI memory was at `0x5fb60000`, and the modem stayed up for about 75 seconds until we turned it off. It did not restart by itself.

### 2026-12-27: talking to the modem

Once online, the modem reported 22 services on the IPC channel, but none for calls, SMS or the SIM card. The kernel source showed that MHI channel 14 is QMI. We put the stock `qmuxd` and 12 libraries into the system, ran them as `radio`, and wrote two read-only query programs.

**17:47, first successful query**:

- Modem version: `MPSS.BO.2.0.1.c3.5-00221-M9635TAARANAZM-1.102393.1` (2017-06-07)
- The device service (DMS) and the network service (NAS) can both be reached.
- The operating mode is `5`, which QMI defines as "shutting down". The modem was still online, and we do not know why it has this value. We assumed that the RIL has to switch it to online mode.
- The network registration query answered "no data" (error 74). There was no SIM card and no RIL at this point.

**17:52, after a reboot, the direct query worked too** (without `qmuxd`, straight through `/dev/mhi_pipe_14`):

- The modem lists 32 services, including everything the RIL needs: data (WDS), device (DMS), network (NAS), SMS (WMS), calls (VOICE), SIM card (UIM), phone book (PBM).
- They were not visible on the IPC channel because they use the QMI channel, not because the modem lacks them.
- There is 1 SIM slot, with status `2` (error). No card was inserted, so that may be the only reason. It has to be checked again with a card.
- The IMS services usually used for VoLTE (`0x12`, `0x1f`, `0x21`) are not in the list. Which way VoLTE takes was left for later.
- Both ways of asking work, with the same version and operating mode `5`.

### 2026-12-27: SIM card inserted (17:57)

After a reboot we asked through `qmuxd`, twice, about 9 seconds apart. Both answers were the same:

| Item | Without card | With card |
|---|---|---|
| SIM slot | `2` (error) | `1` (card present) |
| Network registration | error 74 (no data) | `2` (searching) |
| Operating mode | `5` | `5` |

So the earlier "error" only meant that there was no card, and reading the card works. It was not connected to a network yet. Airplane mode was on at the time.

### 2026-12-27: studying the RIL (compared on the computer only, not run on the phone yet)

The RIL translates between the Android phone system and the modem. We had two parts:

- **Stock RIL**: `libsec-ril.so` of the G9250, from the Android 7 era. It speaks QMI to the Qualcomm modem.
- **Current shell**: `rild.orig` + `libril_sem.so` in our system. It provides interfaces that Android 17 accepts (IRadio 1.4, Samsung ISehRadio 2.2). A friend's Note 5 can make calls with the same `rild` (reported by the tester).

Results of the comparison:

1. **The request numbers are almost the same**: for 1 to 135, the requests that the stock RIL has carry the same names as in the shell. Number 136 differs (stock: read the SIM card ATR, shell: set carrier restrictions) and must not be passed on directly.
2. **The version check passes**: the stock RIL is version 12, the shell wants 6 or higher.
3. **The data formats differ, and this is the biggest problem.** Connected directly, the shell would reject the data or misread it:

   | Returned data | Stock format | What the shell wants |
   |---|---|---|
   | SIM card status | 536 bytes | 440 (the Samsung interface wants 632) |
   | Signal strength | 28 / 48 / 56 bytes | 60 / 80 / 132 (depends on the interface version) |
   | Voice and data registration | a list of strings | a fixed structure (1120 / 1136 bytes) |
   | Cell information | 72 bytes each | 1128 bytes each |

   The format for data connections differs as well; the stock one uses 56 bytes per entry.
4. **Only a few libraries are missing**: `librmnetctl`, `libperipheral_client`, `libqcci_legacy`, `libprotobuf-cpp-full` and `libril-qcril-hook-oem`, all present in the stock firmware. Of the functions that `libsec-ril.so` uses directly, the current system only lacks `strdup8to16`. The system has `libcrypto`, `libxml2` and `libsqlite`, but whether vendor programs can load them, and whether they behave the same, was not tested yet.
5. **The current `rild` is an empty shell** that only sleeps, and the system does not declare any phone interface. Both have to be added later.

**Decision**: write an adapter between the shell and the stock RIL that converts the formats and blocks requests that differ, such as number 136. Start with power-up, SIM status, signal and network registration only, and add SMS, calls and data once that works.

### 2026-12-27: the stock RIL can be loaded on Android 17

We wrote a test program, `uranus_ril_loadtest` (source: [`src/ril/loadtest.c`](../src/ril/loadtest.c)), that loads the stock libraries in order and `libsec-ril.so` last.

**Protection first, then the test**: the stock RIL reads and writes `/efs`, runs external programs, and can force a modem reset through `/dev/esoc-0`. The `radio` account happens to have write access to `/efs`. So the test program intercepts these actions:

- No writing to `/efs`, `/sys` or `/proc`, no access to the modem control node, no running of other programs.
- System properties stay inside the program and do not change the phone's settings.
- QMI requests that change the operating mode, touch the PIN, write to the SIM card, dial, send SMS or connect to the internet are blocked.
- Numbers of 7 digits or more are masked in the log, so that no IMEI or phone number leaks.

**What had to be added**: `strdup8to16`, which the current system no longer has. `libril` and `libperipheral_client` are replaced by our own versions, the rest are stock files. The system's own `libcrypto`, `libxml2` and `libsqlite` work.

**Pitfall**: the first run hung. While reading a system property, the protection code wrote to the log, and the two waited for each other. It worked after that path stopped logging.

**Result** (in a temporary folder on the phone, nothing flashed, modem off): 21 protection checks passed and all 17 libraries loaded. This only proves that it loads, not that it works.

### 2026-12-27: first start of the stock RIL (18:14)

After `RilLoad_test1` was flashed, the modem was online in about 8 seconds, and we started the stock RIL as `radio`:

- `RIL_Init` succeeded, version 8 (`Samsung RIL v3.0`).
- It recognized the modem as `MDM9x35` (HSIC + PCIe).
- The log says `QMI system is initialized`, so it was connected to `qmuxd`.
- **Then it stopped**: it kept retrying `Failed to set LLP mode to interface(rmnet0)`, so we never got to ask for the SIM status. It did not crash within 90 seconds and the modem stayed online.

**Cause**: the name of the network interface is read from `/system/etc/data/netmgr_config.xml`. Our system does not have this stock file, so the RIL used the default `rmnet0`. In our kernel the interface is called `rmnet_mhi0`.

**Second version**: disassembly showed that the RIL skips the whole network interface setup when the property `persist.data.mode` is `tethered`. The second version sets this only inside the test program and does not change the phone. It also includes the stock configuration file for later work on mobile data. It now asks 6 questions in one run: modem version, SIM card, voice registration, data registration, carrier name, signal.

**Pitfall**: the system's `unlink` calls `unlinkat` internally. Both were blocked by the protection, so the program could not even delete its own socket file. It now calls the kernel directly.

### 2026-12-27: the stock RIL reads the SIM card (18:20)

With `RilLoad_test2`, the stock RIL was ready in about 2 seconds, connected to the QMI services for calls, network, SMS, SIM card, phone book and others, and answered all 6 questions:

| Question | Answer |
|---|---|
| Modem version | `G9250ZTS2ERC1` |
| SIM card | **present, 2 applications**, 536 bytes of data (the size we found by disassembly) |
| Voice registration, data registration, carrier name, signal | error 1 (the radio is off) |

The radio state is 0 (off). We left it off on purpose, so errors for the last 4 are expected. The program ended by itself after about 27 seconds without crashing.

**`/efs` check**: after the first version we compared 96 files. 8 had changed, all of them files that the system updates all the time (gyroscope calibration, screen lock, USB log and so on). The `imei` folder was unchanged, and the RIL log shows reads only. `m9kefs1` to `m9kefs3` were unchanged.

**Other errors seen**: the interfaces `rmnet0` to `7` and `rmnet_usb0` to `7` were not found, because this run skipped the interface setup on purpose. This is left for the work on mobile data.

### 2026-12-27: third version, getting ready to turn on the radio

Disassembly of the stock RIL confirmed that it controls the radio with QMI DMS `0x2e` (4 bytes): `0` is on, `1` is off, `5` is power down. The third version adds a radio mode:

1. After the 6 questions, it sends "radio on".
2. It waits up to about 75 seconds and keeps asking for registration, carrier name and signal.
3. When it is registered or the time is up, it sends "radio off" and exits.

Only in this mode does the protection allow `0` and `1`. Reset, power down, factory test and the other values stay blocked, and so do dialling, sending SMS and data.

### 2026-12-27: first connection to a mobile network (18:26)

With `RilLoad_test3`, the radio was turned on through the stock RIL:

| Time | What happened |
|---|---|
| 18:26:00 | "radio on" sent, success, radio state becomes 10 (on) |
| 18:26:06 | first query: voice and data registration are both 1 (registered, home network), technology 14 (4G LTE) |
| 18:26:07 | carrier name: TW Mobile (Taiwan Mobile, 46697) |
| 18:26:11 | "radio off" sent |
| 18:26:14 | radio state back to 0, the program exits |

- After the radio was on, the protection did not block any request, the modem did not restart and the phone did not crash.
- The 99 printed for the signal is the 2G / 3G field and means "no data". The 4G value is in other fields of the same answer that the test program did not print yet, so **the signal strength was still unknown**.
- The RIL log showed `VoPS [1]`, meaning that the 4G network offered VoLTE. That is only the network side and does not mean that our VoLTE works.
- `/efs` was compared after the second version: the `imei` folder and `m9kefs1` to `m9kefs3` were unchanged. The comparison after the third version was still to be done.

### 2026-12-27: first version of the adapter (tested on the computer only)

The stock RIL is from Android 7 and returns different formats than the phone shell of One UI 9 expects. After disassembling both sides, we wrote the adapter `uranus_rild`:

| Data | Stock format | New format |
|---|---|---|
| SIM card status | 536 bytes | 440 bytes, 632 for the Samsung interface |
| Signal | 14 numbers | 33 numbers |
| Voice / data registration | list of strings | structure of 1120 / 1136 bytes |
| Carrier name, SIM files | same | same |

- The phone service is registered even while the modem is off and answers "not ready yet", so the system does not wait forever.
- Only confirmed functions are let through, everything else is answered with "not supported". This version does not handle SMS, calls or data.
- The stock RIL is loaded at most once per boot, so it is not retried over and over after a crash.
- Tests: 180126 format conversion checks and 1270 checks of the complete flow passed, using a fake shell and a fake stock RIL.
- **Checked with the real phone shell (18:40)**: in a temporary folder on the G9250 we loaded `libril_sem.so` and let it process the converted SIM, signal and registration data. 393 checks passed. Nothing was flashed and the modem was off. The adapter itself **had not run on the phone yet**.
- This also showed that the phone lacks 6 phone interface libraries and could not load the shell at all. The flash package has to add them.
- **Flash package made (18:46)**: it contains the adapter, the 6 libraries, the declaration of the phone services and the start-up settings, plus a revert package. 38 checks of the install simulation passed.
- **Android sees the SIM card for the first time (19:08)**: the G9250 booted normally after flashing and the phone app connected to the adapter. The modem was online in about 9 seconds, and Android then showed SIM state `LOADED`, Taiwan Mobile (46697) and baseband version `G9250ZTS2ERC1`. Airplane mode was on, so network and signal were not tested yet.
- **Android registers on 4G (19:10)**: with airplane mode off, voice and data were both in service (LTE), carrier name TW Mobile. "About phone" shows the baseband version and the IMEI.
- **No signal bars**: Android did receive the signal value (about −106 dBm), but the signal bars of One UI only look at a separate Samsung message with the number of bars (11091), which the first version did not send. The second version takes the number of bars from the signal data of the stock RIL and sends it before each signal update; when the modem disconnects it goes to zero. Passed on the computer, not flashed yet.
- **Still 0 bars with the second version (19:25)**: the message arrived, but it said 0. We had read the wrong field: the stock RIL stores the bars in the same number as the error rate (`error rate | bars << 8`), not with the strength. Corrected in the third version, which passed on the computer and was not flashed yet.
- **The third version works (19:31)**: the system received 3 bars of 4G (RSRP −105 dBm). The bars for 2G / 3G are untested.
- **Airplane mode turning on at every boot** comes from the ROM's own `s6_airplane.sh`. It will be removed once the modem can start automatically.
- Two problems were avoided on the way: the empty service for a second SIM card was also running and must not start the adapter at the same time, and if the shell cannot be loaded, the adapter now waits instead of letting the system restart it forever.

## SMS (fourth adapter version, 2026-12-27)

- The formats for sending, receiving, delivery reports and acknowledgements were worked out by disassembling the stock RIL and the new shell, and checked with the real shell on the phone.
- The stock RIL can secretly send an "auto registration" SMS by itself, so the protection only lets through the one message that the system asked for.
- We found that the stock log can contain the text of messages. The content is now never written to the log.
- Flashed to the G9250 at 19:42: normal boot, modem online in 9 seconds, connected to 4G, the SMS centre can be read. Real sending and receiving was still to be tested.
- After booting, airplane mode is on at first (our own boot script) and is turned off after the modem has started.
- 19:45, first real SMS received (a missed call notice). It was acknowledged after about 0.5 seconds and did not arrive twice. Sending was not tested yet.
- The Phone app was missing because we had added a "Wi-Fi only" settings file ourselves in November. At 19:53 we flashed a package that removes it, and the Phone app appeared shortly after unlocking.
- The carriers in Taiwan have announced the end of 3G, so calls depend on VoLTE. The new order: data → VoLTE → GSM / 3G calls (for use abroad, needs people abroad to test).
- Goal for VoLTE later: it should work over both IPv4 and IPv6.
- CDMA was also added to the list (for use abroad), after GSM / 3G calls. Whether the firmware and hardware support it was not checked yet.

## Mobile data (fifth adapter version, 2026-12-27)

- IPv4, IPv6 and dual stack are all implemented. VoLTE will use the same kind of connection later.
- The two formats differ a lot: the new system passes 19 fields, the stock RIL only takes 7. The stock answer is 64 bytes per entry, the shell of the new system wants 831240 bytes.
- The stock code has to be able to configure network interfaces, so it gets one extra network administration permission (not root). It is limited to the modem's own interfaces and cannot touch Wi-Fi.
- Testing with the real shell on the phone caught a mistake: one field ends up in the upper half of the MTU (packet size) and turns it into garbage. The computer tests missed it because we had misunderstood the field there as well. Fixed.
- Flashed to the G9250 at 20:12, and **the first web page over the mobile network loaded (IPv6)**: a 1.37 MB page in about 0.94 seconds.
- IPv4 got an address but no connection: the stock RIL does not supply the subnet size, so the system could not find the gateway. The sixth version calculates it from the address and the gateway.
- Sending SMS costs money, so it was not tested and stayed "written, not verified on a phone" until someone was willing to help.
- 20:22, with the sixth version on the G9250, **both IPv4 and IPv6 work** (dual stack connection). IPv4 only and IPv6 only were not tested; that requires changing the APN in the phone's settings.

## VoLTE (seventh adapter version, 2026-12-27)

- Samsung's own VoLTE program was already in the system. It recognized Taiwan Mobile and the VoLTE identity on the SIM card, but never tried to log in.
- Cause: we did not tell the system that the network supports VoLTE. The stock RIL does report it; we had lost it in the conversion.
- The seventh version adds this value and allows SIM authentication, which is needed to log in to the carrier. The authentication data is not written to the log. A test caught one case where it was not fully masked, and this was fixed.
- All kernel functions for the encrypted connection are enabled. It looked as if the call audio was handled by the phone's processor and not by the modem, but this was not tested yet.
- All computer tests passed. It was not flashed yet, so we did not know if the login would work.
- VoWiFi (Wi-Fi calling) was added to the list, after VoLTE.

### Seventh version on the phone, and the eighth version

- With the seventh version on the phone, the system knew that the network supports VoLTE and set up the dedicated VoLTE connection, but the login failed: we did not get the address of the carrier's VoLTE server.
- One misreading: our masking filter had replaced the address in the log, so it looked as if there was one. In fact it was empty (`0.0.0.0`).
- Cause: the stock code only asks the network for the server address when the connection type is 2. The new system passes 4098, which the stock code does not know.
- The eighth version converts 4098 to 2. It passed on the computer and was not flashed yet, so we did not know if we would get an address or be able to log in.
- Until the login works, incoming calls go straight to voicemail.

### Eighth version on the phone, and the ninth version

- The eighth version got the addresses of the carrier's VoLTE servers, 2 for IPv4 and 2 for IPv6.
- The login still failed: it has to include the cell that the phone is connected to, and the adapter could not answer yet when the system asked the modem for it.
- The ninth version adds the conversion of the cell list. It passed on the computer and in the format test on the phone, and was not flashed yet.

### Ninth version on the phone: VoLTE login works

- 2026-12-27 20:51, the phone logged in to the carrier's VoLTE for the first time.
- The sequence: add the cell information, send the login, the carrier asks for authentication, the SIM card calculates the answer, the encrypted connection is set up, and finally `200 OK`. The connection used IPv6.
- The first attempt failed because there was no cell information yet. The automatic retry about 10 seconds later succeeded.
- Answering, dialling, sound and renewing the login were not tested yet, so we could not say that calls work.

### First incoming VoLTE call

- The first call, at about 20:54, went straight to voicemail. The phone never received a message about it, and the cause was unknown.
- The second call at 20:55 rang, with the call screen and the ringtone. The other side cancelled after about 19 seconds, so it was not answered.
- Answering and sound were still unverified.

### Calls connect, but neither side hears anything

- The first answered call with the ninth version lasted about 19 seconds, and neither side could hear the other. The modem received the other side's voice but did not send any.
- The idea for the tenth version: the audio program cannot find the entry for sound commands in the stock RIL, so the adapter passes them on.
- On its first start after flashing, the tenth version read the SIM card but never got service, and switching airplane mode did not help. After a reboot, the same version connected in 4 seconds. An occasional problem with an unknown cause.
- The tenth version still had no sound. We had been wrong: those sound commands are meant for Samsung modems, and the Qualcomm part of the stock RIL does not implement them at all.

### Eleventh version: how the stock system really does it

- Disassembly of the stock G9250 audio program showed that it uses a separate Qualcomm service called CSD to tell the modem to start the call audio. The earpiece and microphone have to be set first, then the start is sent.
- We wrote a small program for this, the "call sound helper". It does not need root.
- The stock system uses 16000 Hz with 2 channels for calls, we had used 8000 Hz. The audio program already has a switch to always use wideband, and with it the settings match without changing the mixer.
- All tests on the computer and on the phone passed.

### Eleventh version on the phone, and the twelfth version

- With the eleventh version on the phone, VoLTE logged in normally, but the helper could not reach the modem's sound service, so no call was tested.
- One line with the security label was missing from the package, and the system would have refused to start the helper. We noticed it in the check after flashing, fixed it on the spot and flashed again.
- Why it could not connect: the stock library uses another channel in the kernel, and that channel needs a root program to load rules first. We do not use root, so it waited forever.
- The twelfth version makes the helper use the QMUX channel, which already works, without root and without changing the kernel. On the phone it no longer got stuck. Whether it could reach the sound service had to be seen after flashing.

### Twelfth version on the phone, and the thirteenth version

- With the twelfth version on the phone, the helper reached the modem's sound service. A friend called, and we could hear them through both the earpiece and the speaker. This was the first time with call audio.
- But they could not hear us. The log showed that the phone only sent packets that stand for silence.
- This was our mistake: we left out an argument when initializing the sound library, so it used 8000 Hz, which does not match the 16000 Hz of the phone's audio side.
- The thirteenth version passes the argument (0, like the stock system). Computer tests and the install simulation passed. The microphone still had to be tested after flashing.

### Thirteenth version flashed, and the cause of the occasional "no service" (evening of 2026-12-27)

- After flashing the thirteenth version the helper connected to the modem normally, but there was no service on that boot, so the microphone was not tested.
- Comparing the logs of good and bad starts: in the bad ones, all manager numbers inside the stock RIL are higher by 1. The stock code always sends "radio on" to number 1, which another manager had already taken, so the command was dropped.
- The cause is that our adapter let requests through too early. It always waited 5 seconds, but the stock initialization takes about 5.5 seconds. A request that arrives in between shifts the numbers. This explains why it only happened now and then.
- The fourteenth version waits until the stock RIL reports that it has finished (`ril.RildInit`). In the computer test the old version is caught and the new one passes. Not yet verified on the phone.
- Lesson: do not guess with a fixed number of seconds when another program is ready. Wait for its own signal.

### Fourteenth version on the phone, and the speakerphone microphone (evening of 2026-12-27)

- With the fourteenth version, the first boot connected to 4G and VoLTE right away. This time the stock code took about 6.2 seconds, which proves that the old fixed 5 seconds were too short. It takes more reboots before the occasional problem can be called fixed.
- A friend called, and the earpiece worked in both directions. This was the first normal conversation. The microphone fix of the thirteenth version works.
- On speakerphone we could hear the friend, but they could not hear us. (The tester only said that the friend heard nothing; that we can hear the other side on speaker was confirmed with the twelfth version.)
- Checked and ruled out: all switching commands succeed, nothing is muted, and the speaker mixer settings and the microphone supply are the same as in the stock system.
- A clue: the earpiece uses the main microphone, the speakerphone uses the second one. When this system records, both channels take the main microphone, so the second microphone had never been checked on its own.
- Detours: we first thought a recording would measure the second microphone, until the settings showed that it was not connected. For a while we also thought that we had broken it ourselves on December 20, but a comparison showed that it had always been like this.
- What we did: a test package makes the main microphone the primary one on speakerphone and restores the stock recording path, so that the second microphone can be measured separately.
- After flashing, the second boot also connected to 4G and VoLTE without problems.
- We measured the volume for 8 seconds. The main microphone is fine. The second one returns a constant value, without even background noise. So the other side hears nothing on speakerphone because the second microphone has no signal. Whether it lacks power, lacks a clock or is broken was not determined.
- The friend called again: on speakerphone they could now hear us, but it was very muffled, and the earpiece was a bit muffled too.
- Compared with the stock settings, our speakerphone microphone goes through an extra equalizer that lowers the high tones by 5 dB, and the gain of the earpiece microphone is about 9 dB lower.
- The two calls used different codecs, one narrowband and one wideband. Narrowband always sounds duller, and we cannot change that part.
- Detour: we saw that writing the settings of the noise reduction chip failed and thought it happened every time. The complete log showed that it only affects the first stretch of a call after booting.
- The second microphone test package removes the equalizer and restores the stock gain. After flashing, a friend called for about 18 seconds in high quality, and the tester said it had become clear. The speakerphone was only used for about 3 seconds, so distortion and echo still had to be checked.
- Still open: on the first call after booting, writing the tuning of the noise reduction chip fails (on two boots in a row). It works after switching between earpiece and speaker.

### Automatic start, and the sound of the first call (2026-12-27)

- The real reason for the failed settings on the first call is the order: the audio program writes them first, but the kernel only loads the chip firmware when the call audio is opened.
- We first wanted to use the kernel's preload function, but this kernel does not offer a switch for it. So we wrote a small program, `uranus_audiowarm`: before the modem starts, it opens and closes the call audio channel once, without using the microphone or the speaker.
- `uranus_modem.sh` starts the modem automatically once the phone has booted. If the phone restarts twice in a row during this start, the next boot skips it, to avoid an endless loop.
- The ROM's own "turn on airplane mode at boot" was removed at the same time.
- On the first boot after flashing, the phone connected to 4G by itself after about 22 seconds, without any help, and then logged in to VoLTE. The sound of the first call was still to be tested.

### Call tests after the automatic start, and the third microphone version (late on 2026-12-27)

- On the first call after booting, the noise reduction settings were written correctly and the earlier error did not come back (verified on 1 boot only).
- In the 4 calls that connected, we could hear the other side through both the earpiece and the speaker.
- Two microphone problems were left: through the earpiece our voice was very muffled, and on speakerphone it was clear but only close to the phone.
- The suspected causes (not proven): the second microphone has no signal, but the noise reduction chip uses it as a reference for the earpiece. And after switching the speakerphone to the main microphone, its volume was still set for a secondary microphone, about 6 dB lower than the stock setting for the primary one.
- The third test package, `UranusOS_SpkMic_G9250_test3.zip`, sends the main microphone straight to the modem for the earpiece (the stock system has this path as well) and sets the speakerphone gain back to 140. 24 checks of the simulation passed. Flashed to the G9250 at 23:47: normal boot, 4G and VoLTE connected by themselves (second successful automatic start), sound not tested yet.
- The friend's first call went to voicemail. The phone's log does not contain this call, so the carrier never sent it. It may be related to the modem's "voice domain" setting of 0, not proven.
- Tested at 23:51 (first call after booting): it rang and connected right away. Earpiece and speakerphone were both clear, and the speakerphone also picked up the voice from a distance. The third microphone version works.
- A clue about the voicemail: the voice domain of the modem is 0, which QMI defines as "traditional calls only". The next idea was to change it to 3 (VoLTE preferred). Not done yet, and not certain to be the cause.

### Voice domain test package (2026-12-28)

- Goal: let the modem tell the carrier "VoLTE preferred for voice" and see if fewer calls go to voicemail.
- How: our own `uranus_voicedomain` sends one setting (voice domain 3) after every start of the modem, marked as valid only until the modem powers down, so the modem's settings are not changed permanently.
- The format is not a guess; it was produced by the encoder in the stock library.
- 16 checks of the program, 24 of the start script and the install simulation passed. Whether it helps was unknown.
- Flashed to the G9250 at 00:00 on December 28: the modem accepted it, the setting changed from 0 to 3, the stock RIL also reads 3, and 4G and VoLTE work. From 00:06 a friend called 5 times and all 5 calls rang; the microphone worked too. Because the voicemail problem was occasional, the first call after a longer rest, after a fresh boot and after a renewed VoLTE login still has to be tested.

## Safety rules

- Never flash the stock `modem.bin`, CP or EFS.
- Do not test the modem on a phone without a backup of `m9kefs1` to `m9kefs3`.
- Never publish EFS backups, IMEI numbers or signing keys.
- Do not use this on models with a Samsung modem: the same pin has a different purpose there.

## Research on Wi-Fi calling, 3G and CDMA (2026-12-28)

- **Outgoing calls**: with VoLTE the other side rings and the sequence looks normal. The call was not answered this time.
- **Wi-Fi calling**: Samsung's service and `eris`, the program for the encrypted tunnel, were already running; only the switch in the settings was off. `eris` asks the stock RIL directly for SIM authentication. Disassembly showed that the request and answer formats match on both sides. So the first step was to turn on the switch without changing any code. **No test result yet.**
- **3G**: the stock RIL has complete call functions, but the adapter was not connected to them and the protection blocked dialling. Next step: add the call requests and the conversion of the call list.
- **CDMA**: the modem itself reports CDMA support and the stock RIL has the code for it. The adapter only handled GSM formats, so this has to be added separately.
- There is no 3G or CDMA network in Taiwan. Both need testers abroad.

## The modem is gone after the phone wakes up (2026-12-28, fixed later, see "Connection lost after sleep: cause found")

With the screen off, the phone slept for short periods several times without problems. But once, after waking up, the modem had been reset and was back in its first boot program. `mdm_helper` sent the firmware again by itself but failed because the EFS sync port never appeared, so only a reboot helped.

The cause was unknown: it could be the kernel's sleep sequence or a crash of the modem itself. The kernel log from that moment had already been overwritten. The next step was to reproduce it and keep the kernel log.

On 2026-12-28 the tester left the phone alone for another seven or eight minutes and the connection was not lost. Nothing had been changed and the log had not been checked to see if the phone really slept, so this did not count as fixed.

## Wi-Fi calling: from data not entering the tunnel to a working login (2026-12-28)

- After turning on Wi-Fi calling, the carrier's server accepted the SIM authentication and the encrypted tunnel was set up. This proves that the card supports it.
- First problem: Samsung's Wi-Fi calling program expects the mobile network interface to be called `rmnet1`. Ours are called `rmnet_data*`. It could not find the interface and disconnected after 20 seconds. With the property `ril.data.intfprefix` set to `rmnet_data`, the tunnel stays up and the login is sent.
- Second problem: the login got no answer because the data did not enter the tunnel. `netd` first turns on a newer kernel option, `NETLINK_EXT_ACK`. Kernel 3.10 does not know it, so `netd` gives up on the forwarding rules but still reports success.
- Planned fix: let the kernel accept this option (it does not have to do anything) and write the interface name into the start-up settings. Not verified on the phone yet.
- The test packages (kernel `ModemTest test2`, interface name `VoWifi test1`, both with revert packages) passed the install and revert simulation and were flashed on 2026-12-28.
- Result: both fixes work. The forwarding rules were set up and the tunnel was no longer dropped because of the missing interface. But the Wi-Fi calling icon still did not appear, and the system closed the tunnel after about 5 seconds.
- The new cause was in our adapter: in airplane mode the system still asks for registration, carrier name and network selection mode. The stock RIL answers all of them with "radio not available". One UI then discards the whole query, including the "registered" state of Wi-Fi calling, and the call program withdraws its connection request.
- Fifteenth adapter version: while the radio is off, these questions get a normal answer, "not registered". It passed the computer tests and the format test on the phone and was flashed on 2026-12-28. Boot, 4G and VoLTE are fine, and Wi-Fi calling logged in for the first time (airplane mode + Wi-Fi, login completed in about 0.55 seconds, the icon appeared). A friend then called once and the call was answered, with voice packets in both directions and none lost. Here the audio is handled by the processor and not by the modem. Outgoing calls ring on the other side (that call was not answered). Sound after an outgoing call connects, long calls and switching networks during a call are untested.

## 3G and CDMA calls: written, but no network to verify them (2026-12-28)

- Disassembly showed that the first 24 bytes of a dial request are the same on both sides. The Samsung interface adds extra data whose "domain" field is not filled in and must not reach the stock RIL, so only the first part is passed on, as an ordinary voice call.
- The call list has to be converted: 72 bytes per call in the stock format, 88 in the new system, with the encryption and extra data in different places.
- The sixteenth adapter version adds dialling, answering, hanging up, switching, conference, keypad tones and the reason for the end of a call, as well as SMS, registration and signal bars for CDMA.
- The protection now allows dialling and hanging up only when the system asked for it. Anything the stock code sends by itself is still blocked. Numbers are not logged.
- All computer tests passed (format conversion, flow, install simulation), and so did the format test with the real shell on the phone (546 checks). Flashed on 2026-12-28, boot and 4G are normal.
- Taiwan has no 3G or CDMA, so **we do not know if calls connect or have sound**. People with such a network have to test it. The request for emergency calls is connected but was never tested.
- Not done: handing over a VoLTE call to 3G, USSD, call forwarding.

## Connection lost after sleep: cause found (2026-12-28)

- After the tester left the phone alone, the modem was gone again, and this time the kernel log was saved. The first minutes had been fine only because the phone never slept. The connection was lost the first time it went to sleep and woke up.
- On waking up, PCIe has to be connected again, but the kernel says that the clock pin `gpv6-1` is already taken by the pin controller. The link cannot come back, the kernel forces a modem restart, and the restart runs into the same error.
- The device tree of CometKernel claims 5 pins of the modem at boot; the stock G9250 does not. The first connection does not need to reset these pins, so nobody noticed. The failure of a second start without a reboot very likely has the same cause.
- The fix (`ModemTest test3`) only changes the device tree and sets these 5 pins back to how the stock phone has them. The kernel code is unchanged. The install simulation passed, and it was flashed on 2026-12-28. Boot and 4G are normal and the pin error did not come back.
- Result: it works. The phone slept 8 times, about 4 minutes in total, and the modem was online after every wake-up, with 0 pin errors. Afterwards an incoming VoLTE call rang, and an outgoing call rang on the other side (neither was answered). Several hours and a whole night are untested.

## Combining everything into the final flash package and source package (2026-12-28)

- The tester reported that calls work. All test packages were combined into one `OneUI9.0_Mdm9635M_Patch.zip` with a revert package. It can be installed directly on the public version 1.3.
- The stock Samsung and Qualcomm files are not included. A tool extracts 45 files from the user's own firmware, and the installer checks each one.
- All query programs used for testing were removed. 82 checks of the simulation passed, including failed writes, damaged files, wrong models and interrupted installs.
- Everything was built once more from the source package, and the programs and the flash package came out identical. The combined package had not been flashed yet.

## First real test of sending an SMS (2026-12-28)

- The tester paid for 1 message, and the other side received it.
- The phone was not connected to the computer and there is no log, so we do not know if it went over VoLTE (IMS) or over the RIL. Long messages of more than 70 characters are untested.

## Use after one night (2026-12-28)

- The tester switched the phone off for a night (about 9.6 hours). After it was switched on, the modem started by itself and was online in 9 seconds. SIM card, 4G and voice settings were fine, checked in the log.

## The combined package on the phone for the first time (2026-12-28)

- `OneUI9.0_Mdm9635M_Patch.zip` was installed on the G9250. All files were verified and the IMEI partitions were unchanged.
- After booting, the modem started by itself, was online in 9 seconds, and 4G and VoLTE worked. The tester made and received calls, and the sound was very clear.
- This phone already had the test packages. Installing on a clean public 1.3 has not been tried on a phone.

## Another test after renaming the kernel (2026-12-28)

- A script now creates the kernel name from the model: `3.10.108-CometKernel-V1.3-G9250-9x35`. The code did not change; compared with the previous build, only the name and the build information differ.
- After flashing it to the G9250, the modem was online in 9 seconds, 4G and VoLTE worked, and the IMEI partitions were unchanged. The tester confirmed that calls, photos and video recording all work.

## Turning it off and on within the same boot: fixed (2026-12-28)

Only the modem is switched off and on again while the phone keeps running. The tester wanted this fixed before publishing.

- **First a real test, and it failed.** The firmware was sent and the modem was ready, but about 11 seconds later it reset itself. There was no error about claimed pins this time, so the earlier guess "same cause as the loss after sleep" was wrong. There were three causes:
  1. **The kernel switched interrupts off and never on again.** When the modem is switched off, `esoc-mdm-4x.c` calls `exynos_pcie_disable_irq`. Nothing in the whole kernel does the opposite. On the second start `cp2ap_wake` never arrived and PCIe could not connect. The stock system restarts the whole phone when the modem fails, so it never ran into this. Fix: a new `exynos_pcie_enable_irq` restores the interrupts before the modem is switched on.
  2. **The adapter loaded the stock RIL only once per boot.** We had done this on purpose, so that it would not try again and again after a crash. Fix: when the modem goes offline, the adapter ends itself, the system starts it again, and it loads the stock RIL the next time the modem is online. If it crashes while the modem is online, it still does not try again.
  3. **The kernel kept an outdated "reset" mark.** With the first two fixed, the modem stayed online, but the SIM card could not be read. Nobody had `/dev/mhi_pipe_14` open when the modem was switched off, so nobody collected the mark. The new `qmuxd` read it as soon as it opened the pipe, thought the connection was lost again, and every QMI connection after that failed. Restarting only `qmuxd` brought it back, which proved the cause. Fix: `mhi_uci.c` drops a mark nobody collected once the modem is back.
- The hazard in `mhi_uci.c` was fixed as well: when a program is killed while waiting for data, the kernel no longer loops forever.
- New command that restarts only the modem: `setprop debug.uranus.modem restart`. It switches the modem off, waits until it is offline, switches it on again and sets "prefer VoLTE for voice" again.
- **Result: 3 out of 3 restarts within the same boot worked.** Each time, about 28 to 34 seconds after the command, the SIM card and 4G were back. VoLTE logged in again, the voice domain was 3, the sound service connected and the kernel showed no errors. The IMEI partitions were the same before and after flashing.
- After the third restart, without rebooting the phone, a friend called: earpiece and loudspeaker were clear on both sides.
- If the modem fails by itself, it is not restarted automatically yet. The command has to be given by hand.

## v1.1: call sound could disappear (2026-12-29)

After installing v1.0 on a clean UranusOS 1.3, the sound of calls is likely to disappear. We missed this.

- **How it was found:** the same modem files were put into an internal test build for a second Qualcomm model, the SM-G9208. SIM card, 4G and VoLTE worked, but during calls the earpiece, the loudspeaker and the microphone all went silent together.
- **Cause:** the log showed 7 crashes of the audio service, all in `audio_route_update_path` of the 32-bit `libaudioroute.so`. When a call changes or ends its sound path, the settings are restored in reverse order. The function used the wrong register to check the type of an entry, got an empty name and crashed. This is an error in the system itself, not in the modem.
- **Why it was not seen on the G9250:** the G9250 used for development already had this fix, installed earlier for a different problem. It was not added to the list when the packages were merged.
- **Fix:** 3 bytes starting at `0x262e`, `c8 eb c8` becomes `c1 eb c1`, as done in HalleyOS. The package does not contain the library. The installer changes the phone's own copy and compares checksums before and after; if they do not match, it stops and changes nothing.
- **Result:** with this fix on the SM-G9208, 2 calls switched between earpiece and loudspeaker 4 times in total. The audio service did not crash again and voice data went both ways. The v1.1 package itself has only been simulated on a computer, it has not been flashed to a phone yet.
- **SIM card:** if the SIM card is removed or changed while the phone is on, the modem does not read it again, the system shows the card as restricted and airplane mode cannot be switched. Power off before inserting the card and it works.

## For anyone who wants to continue

- For open problems and untested items, see [section 12 of the edited version](DEVELOPMENT.en.md).
- Turn airplane mode off before testing the RIL, signal, SMS or calls. Otherwise the modem's radio is off and it is easily mistaken for a failure.
- To test sleep, look at `/sys/kernel/debug/suspend_stats`. It is not enough that the connection was not lost.
- Before saving logs, mask the IMEI, IMSI, phone numbers, message texts and SIM authentication values.
- Kernel: **CometKernel V1.3** by **garrett20090** + Qualcomm modem support added by **BanLeng**. The GitHub project `yaxiaiyuting/g9209-mdm9635` was only used as a reference.
