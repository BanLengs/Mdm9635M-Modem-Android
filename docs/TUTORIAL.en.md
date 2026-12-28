# Tutorial: take the Qualcomm modem files out of the stock firmware and add our patch

[繁體中文](TUTORIAL.zh-TW.md)

This tutorial was tested on the SM-G9250. Models with a Samsung Shannon modem (G920F, G925F, G928F, N920C, N9208 and others) have a different modem and are not supported; do not install it there. Other Qualcomm models (G9200, G9208, G9209, G9280, N9200 and others) were not ported or tested, so the installer refuses them too. The complete list is under [Models in the README](../README.en.md#models).

## Why you have to take the files out yourself

The modem needs 45 stock files (from 36 different source files) by Samsung and Qualcomm. They are copyrighted and not included. We only provide a tool that takes them out of your own official firmware.

| File | Where it comes from |
|---|---|
| `OneUI9.0_Mdm9635M_Patch.zip` | from us: kernel, our own programs and settings |
| `OneUI9.0_Mdm9635M_Stock.zip` | **made by you with the tool**; do not publish or share it |
| `OneUI9.0_Mdm9635M_Patch_Revert.zip` | from us: removes everything again |

## What you need

- SM-G9250 with UranusOS (One UI 9) and TWRP. Only bootloader `G9250ZTS2ERC1` was tested.
- The UranusOS kernel without root. If you installed Magisk or another kernel, put the original one back first, otherwise the installer stops.
- A computer with Python 3 and `adb`.
- The AP file of the official firmware `G9250ZTS2ERC1` (`AP_G9250ZTS2ERC1_….tar.md5`). Other versions contain different files and the tool refuses them.
- At least 50% battery.

## Step 1: back up the IMEI partitions

`m9kefs1` to `m9kefs3` hold the IMEI of this phone and are very hard to repair. Boot into TWRP and connect the phone. On Windows use the Command Prompt, not PowerShell.

```bash
adb exec-out cat /dev/block/platform/15570000.ufs/by-name/m9kefs1 > m9kefs1.img
```

```bash
adb exec-out cat /dev/block/platform/15570000.ufs/by-name/m9kefs2 > m9kefs2.img
```

```bash
adb exec-out cat /dev/block/platform/15570000.ufs/by-name/m9kefs3 > m9kefs3.img
```

Checksums on the phone:

```bash
adb shell md5sum /dev/block/platform/15570000.ufs/by-name/m9kefs1 /dev/block/platform/15570000.ufs/by-name/m9kefs2 /dev/block/platform/15570000.ufs/by-name/m9kefs3
```

You should see 3 lines. Calculate the MD5 of the 3 files on the computer; **both sides must be identical**. Also make a backup of EFS in the TWRP "Backup" menu.

These backups contain your IMEI. Keep them safe and never upload them.

## Step 2: take out the stock files

Unpack the source package and run this inside its folder, with the name of your own file:

```bash
python3 tools/make_stock_zip.py AP_G9250ZTS2ERC1_xxx.tar.md5
```

The firmware does not have to be unpacked; the tool only reads it. You should see 45 lines with `ok` and at the end:

```
done: OneUI9.0_Mdm9635M_Stock.zip 2793527 bytes, 45 files
```

The size may differ slightly with other compression libraries.

| Message | Meaning |
|---|---|
| `no system.img in this file` | wrong file, use the one that starts with AP |
| `DIFFERENT VERSION`, `MISSING` | wrong firmware version or model |

To look around in the firmware yourself:

```bash
python3 tools/ap_extract.py AP_G9250ZTS2ERC1_xxx.tar.md5 find "qmi|ril"
```

The complete list is in `tools/stock_files.txt`: stock path, partition, target path and checksum.

## Step 3: install

Start the phone normally, unlock it and copy the files:

```bash
adb push OneUI9.0_Mdm9635M_Patch.zip OneUI9.0_Mdm9635M_Stock.zip OneUI9.0_Mdm9635M_Patch_Revert.zip /sdcard/
```

Reboot into TWRP and install only the **Patch** (it finds the Stock zip by itself):

```bash
adb shell twrp install /sdcard/OneUI9.0_Mdm9635M_Patch.zip
```

You can also use "Install" on the TWRP screen. At the end you should see:

```
Done. Reboot, then turn airplane mode off.
```

What the installer does:

1. Checks the model, the kernel version and every file. If anything does not match it stops and changes nothing.
2. Copies `m9kefs1` to `m9kefs3` for the modem. The real partitions are only read.
3. Saves the old kernel in `/sdcard/UranusOS_boot_backup`.
4. Writes the files and the kernel and checks each one. If a write fails, everything is put back.

| Error | What to do |
|---|---|
| `Stock.zip not found` | do step 2 and put it in the same folder as the Patch |
| `BOOT is not from UranusOS` | put the UranusOS kernel back first |
| `... is a different version` | a system file was changed, or this UranusOS version is not supported |
| `data not readable` | unlock the data partition in TWRP first |

## Step 4: after the reboot

1. Insert the SIM card **while the phone is off**, then start and unlock it and wait about one minute. Always power off before you insert or remove the SIM card later, too. If you do it while the phone is on, the card is not read until you reboot.
2. **Turn airplane mode off.** Older UranusOS versions switch it on automatically. This package removes that, but does not switch it off for you.
3. 4G should appear in the status bar, later the VoLTE icon if your carrier supports it.
4. The phone app comes back; it may take a moment after unlocking.
5. Wi-Fi calling: Settings → Connections → Wi-Fi Calling.

Check that the modem is online:

```bash
adb shell cat /sys/bus/msm_subsys/devices/subsys0/state
```

You should see `ONLINE`.

If there is no service, read the log of our programs:

```bash
adb logcat -d -s uranus_modem uranus_rild uranus_callsound
```

`uranus_modem` should say `modem online after … s`. Check the log for phone numbers and other personal data before you share it.

To keep the modem off (saves battery), run this and reboot; set it to `1` to switch it on again:

```bash
adb shell setprop persist.vendor.uranus.modem 0
```

To restart only the modem without rebooting the phone (signal is back after about 30 seconds; do not use it during a call):

```bash
adb shell setprop debug.uranus.modem restart
```

## Updating from v1.0 to v1.1

v1.1 fixes calls where the earpiece, the loudspeaker and the microphone may all go silent. The kernel has not changed.

1. Do not revert first. Install the v1.1 `OneUI9.0_Mdm9635M_Patch.zip` in TWRP.
2. The Stock zip is not needed if all files of v1.0 are still in place.
3. To go back later, use the v1.1 revert package.

## Going back

Install `OneUI9.0_Mdm9635M_Patch_Revert.zip` in TWRP. It removes every added file, restores the original settings and installs a V1.3 kernel with the modem switched off, which saves battery. This is **not** the kernel you had before; to get that one back, write the image from `/sdcard/UranusOS_boot_backup` to BOOT in TWRP. The EFS copies stay in `/data/vendor/uranus_mdm`.

## Building from source (developers)

1. Build the programs (Android NDK r27c):

   ```bash
   NDK=/your/path/android-ndk-r27c sh build.sh
   ```

2. Run the tests on the computer:

   ```bash
   sh test.sh
   ```

3. Build the kernel: download the [kernel source](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m) (the changes are already applied; you can use `git clone --depth 1 -b v1.0-mdm9635m https://github.com/BanLengs/Cometkernel-7420.git`), install clang 12, `aarch64-linux-gnu-` binutils, bc, flex and bison, and run `./build_uranus.sh SM-G9250 4`. The result is `arch/arm64/boot/Image`. The configuration must not contain `CONFIG_KSU=y`; the script checks this.

4. Get the original ROM files out of our Patch and Revert packages:

   ```bash
   python3 tools/get_rom_files.py OneUI9.0_Mdm9635M_Patch.zip OneUI9.0_Mdm9635M_Patch_Revert.zip rom
   ```

5. Put the boot image together. `ROM_boot.img` is the UranusOS boot image for the G9250:

   ```bash
   python3 tools/make_boot.py ROM_boot.img Image rom/boot_new.img
   ```

6. Create the packages:

   ```bash
   python3 tools/make_patch.py rom rom/boot_new.img rom/boot_modemoff.img .
   ```

## Does it work on other systems?

Not by just installing it. What can be reused:

| Part | Other Android versions / AOSP |
|---|---|
| Kernel changes | yes, with the same 3.10 kernel source |
| Modem start, `qmuxd` | mostly, with adapted init files and permissions |
| `uranus_rild` | needs a `libril_sem.so` of the same version. AOSP has none, so the data layouts must be checked again |
| VoLTE, Wi-Fi calling | no, they use Samsung's own IMS from One UI |

This is a judgement from the dependencies; only One UI 9 was tested. For AOSP see the [research directions](AOSP.en.md).
