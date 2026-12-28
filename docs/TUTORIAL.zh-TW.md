# 教學：從原廠韌體取出高通數據機檔案，再加入我們的修補

[English](TUTORIAL.en.md)

本教學在 SM-G9250 上實測。使用三星 Shannon 數據機的機型（G920F、G925F、G928F、N920C、N9208 等）數據機不同，不支援，不可安裝。其他高通機型（G9200、G9208、G9209、G9280、N9200 等）沒有移植和測試過，安裝程式也會拒絕。完整清單見 [README 的機型](../README.md#機型)。

## 為什麼要自己取出檔案

數據機需要三星和高通的 45 個原廠檔案（36 個不同的來源檔）。這些檔案有版權，我們沒有附，只提供工具，從你自己的官方韌體取出。

| 檔案 | 從哪裡來 |
|---|---|
| `OneUI9.0_Mdm9635M_Patch.zip` | 我們提供：核心、自己寫的程式和設定 |
| `OneUI9.0_Mdm9635M_Stock.zip` | **你自己用工具產生**，不要公開或轉傳 |
| `OneUI9.0_Mdm9635M_Patch_Revert.zip` | 我們提供：還原用 |

## 需要準備

- SM-G9250，已安裝 UranusOS（One UI 9），有 TWRP。只測過開機程式版本 `G9250ZTS2ERC1`。
- 沒有 root 過的 UranusOS 核心。裝過 Magisk 或別的核心，要先換回來，否則安裝程式會停止。
- 電腦：Python 3 和 `adb`。
- 官方韌體 `G9250ZTS2ERC1` 的 AP 檔（`AP_G9250ZTS2ERC1_….tar.md5`）。其他版本的檔案不同，工具會拒絕。
- 手機電量 50% 以上。

## 第 1 步：備份 IMEI 分割區

`m9kefs1`–`m9kefs3` 存著這支手機的 IMEI，壞掉就很難救回來。先把手機開到 TWRP，接上電腦。Windows 請用「命令提示字元」，不要用 PowerShell。

```bash
adb exec-out cat /dev/block/platform/15570000.ufs/by-name/m9kefs1 > m9kefs1.img
```

```bash
adb exec-out cat /dev/block/platform/15570000.ufs/by-name/m9kefs2 > m9kefs2.img
```

```bash
adb exec-out cat /dev/block/platform/15570000.ufs/by-name/m9kefs3 > m9kefs3.img
```

核對手機上的檢查碼：

```bash
adb shell md5sum /dev/block/platform/15570000.ufs/by-name/m9kefs1 /dev/block/platform/15570000.ufs/by-name/m9kefs2 /dev/block/platform/15570000.ufs/by-name/m9kefs3
```

正常會看到 3 行。再算電腦上 3 個檔案的 MD5，**兩邊要完全相同**。另外在 TWRP 的「備份」勾選 EFS 備份一次。

備份含有 IMEI，存在安全的地方，不要上傳。

## 第 2 步：取出原廠檔案

解壓縮原始碼包，在它的資料夾裡執行，檔名換成你自己的：

```bash
python3 tools/make_stock_zip.py AP_G9250ZTS2ERC1_xxx.tar.md5
```

韌體不用先解壓縮，工具只會讀取它。正常會看到 45 行 `ok`，最後一行是：

```
done: OneUI9.0_Mdm9635M_Stock.zip 2793527 bytes, 45 files
```

檔案大小可能因電腦的壓縮程式而略有不同。

| 看到的訊息 | 意思 |
|---|---|
| `no system.img in this file` | 選錯檔案，要用 AP 開頭的那個 |
| `DIFFERENT VERSION`、`MISSING` | 韌體版本或機型不對 |

想自己看韌體裡有什麼：

```bash
python3 tools/ap_extract.py AP_G9250ZTS2ERC1_xxx.tar.md5 find "qmi|ril"
```

完整清單在 `tools/stock_files.txt`：原廠路徑、放到哪個分割區、目標路徑和檢查碼。

## 第 3 步：安裝

手機正常開機並解鎖後，把兩個檔案傳進去：

```bash
adb push OneUI9.0_Mdm9635M_Patch.zip OneUI9.0_Mdm9635M_Stock.zip OneUI9.0_Mdm9635M_Patch_Revert.zip /sdcard/
```

重開到 TWRP，只安裝 **Patch**（Stock 不用安裝，Patch 會自己去找它）：

```bash
adb shell twrp install /sdcard/OneUI9.0_Mdm9635M_Patch.zip
```

也可以在 TWRP 畫面選「安裝」。最後應該看到：

```
Done. Reboot, then turn airplane mode off.
```

安裝程式會做這些事：

1. 核對機型、核心版本和每個檔案。任何一項不符就停止，什麼都不改。
2. 複製 `m9kefs1`–`m9kefs3` 給數據機用，真正的分割區只讀取。
3. 把舊核心備份到 `/sdcard/UranusOS_boot_backup`。
4. 寫入檔案和核心，每個都核對。寫入失敗會全部放回原狀。

| 錯誤訊息 | 怎麼處理 |
|---|---|
| `Stock.zip not found` | 做第 2 步，把它和 Patch 放在同一個資料夾 |
| `BOOT is not from UranusOS` | 先換回 UranusOS 的核心 |
| `... is a different version` | 系統檔改過，或不是支援的 UranusOS 版本 |
| `data not readable` | 先在 TWRP 解鎖資料分割區 |

## 第 4 步：開機後

1. **關機時**插入 SIM 卡，再開機並解鎖，等約 1 分鐘。之後要插拔 SIM 卡，也請先關機；開著機插拔會讀不到卡，要重開機才會恢復。
2. **關掉飛航模式**。舊版 UranusOS 會自動打開它，這個包會拿掉自動開啟，但不會替你關掉。
3. 狀態列應該會出現 4G，之後出現 VoLTE 圖示（電信商要支援）。
4. 電話 App 會回來，解鎖後可能要等一下。
5. Wi-Fi 通話：設定 → 連接 → Wi-Fi 通話。

確認數據機在線：

```bash
adb shell cat /sys/bus/msm_subsys/devices/subsys0/state
```

正常會看到 `ONLINE`。

沒有服務時，看我們程式的紀錄：

```bash
adb logcat -d -s uranus_modem uranus_rild uranus_callsound
```

`uranus_modem` 正常會有 `modem online after … s`。分享紀錄前，請自己檢查有沒有電話號碼等個人資料。

不想自動啟動數據機（比較省電），執行後重開機；改成 `1` 就恢復：

```bash
adb shell setprop persist.vendor.uranus.modem 0
```

手機不用重開機，只重新啟動數據機（約 30 秒後恢復訊號，通話中不要用）：

```bash
adb shell setprop debug.uranus.modem restart
```

## 從 v1.0 更新到 v1.1

v1.1 修正通話時聽筒、擴音和麥克風可能一起沒聲音的問題，核心沒有改變。

1. 不用先還原，直接在 TWRP 安裝 v1.1 的 `OneUI9.0_Mdm9635M_Patch.zip`。
2. v1.0 的檔案都還在的話，不需要 Stock 檔。
3. 之後要還原，請用 v1.1 的還原包。

## 還原

在 TWRP 安裝 `OneUI9.0_Mdm9635M_Patch_Revert.zip`。它會移除所有加入的檔案，恢復原本的設定，並裝上數據機關閉、比較省電的 V1.3 核心。這**不是**你原本的核心；要用原本的，請在 TWRP 把 `/sdcard/UranusOS_boot_backup` 裡的映像寫回 BOOT。EFS 副本會留在 `/data/vendor/uranus_mdm`。

## 從原始碼製作（開發者）

1. 編譯程式（Android NDK r27c）：

   ```bash
   NDK=/你的路徑/android-ndk-r27c sh build.sh
   ```

2. 執行電腦上的測試：

   ```bash
   sh test.sh
   ```

3. 編譯核心：下載[核心原始碼](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m)（修改已經套用；可用 `git clone --depth 1 -b v1.0-mdm9635m https://github.com/BanLengs/Cometkernel-7420.git`），安裝 clang 12、`aarch64-linux-gnu-` binutils、bc、flex、bison，執行 `./build_uranus.sh SM-G9250 4`。產生的檔案是 `arch/arm64/boot/Image`。設定檔裡不可有 `CONFIG_KSU=y`，腳本會檢查。

4. 取出 ROM 原本的檔案（從我們的 Patch 和 Revert 包）：

   ```bash
   python3 tools/get_rom_files.py OneUI9.0_Mdm9635M_Patch.zip OneUI9.0_Mdm9635M_Patch_Revert.zip rom
   ```

5. 組合核心映像。`ROM_boot.img` 是 UranusOS 的 G9250 核心映像：

   ```bash
   python3 tools/make_boot.py ROM_boot.img Image rom/boot_new.img
   ```

6. 產生刷機包：

   ```bash
   python3 tools/make_patch.py rom rom/boot_new.img rom/boot_modemoff.img .
   ```

## 其他系統能用嗎

不是裝上就能用。可以重複利用的部分：

| 部分 | 其他 Android 版本／AOSP |
|---|---|
| 核心修改 | 可以，適用同一份 3.10 核心原始碼 |
| 數據機啟動、`qmuxd` | 大致可以，要改 init 設定和權限 |
| `uranus_rild` | 要有版本相同的 `libril_sem.so`。AOSP 沒有，資料格式要重新對過 |
| VoLTE、Wi-Fi 通話 | 不行。它們使用 One UI 裡三星自己的 IMS |

以上是依程式的相依關係判斷，只在 One UI 9 上實測過。想研究 AOSP 請看 [AOSP 研究方向](AOSP.zh-TW.md)。
