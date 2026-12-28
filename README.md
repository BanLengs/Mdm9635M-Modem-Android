# 高通 MDM9635M 數據機修復（One UI 9 已實測，其他 Android 版本和 AOSP 開發測試）

**繁體中文** | [English](README.en.md)

讓 Android 7 時代的高通數據機在新版 Android 上重新運作，**不用 root**。

| 系統 | 狀態 |
|---|---|
| One UI 9（UranusOS、Android 17） | ✅ 在 SM-G9250 實測，有刷機包 |
| 其他 Android 版本、其他 One UI 版本、以 AOSP 為基礎的系統 | 🧪 希望支援，**還沒有測過，也沒有刷機包**；歡迎開發者用這裡的原始碼移植和測試，請看[移植說明](docs/AOSP.zh-TW.md) |

| 功能 | 狀態 |
|---|---|
| 4G、訊號格、行動上網（IPv4＋IPv6） | ✅ |
| 收簡訊 | ✅ |
| 傳簡訊 | ✅ |
| VoLTE 接聽、撥出、聲音 | ✅ |
| Wi-Fi 通話 | ✅ |
| GSM／3G、CDMA | 🧪 **不保證能用，待測試**。我們沒有網路可以測，有需要請自行測試、研究 |
| 緊急電話 | 🧪 從來沒有測過，**不可依賴** |

除了特別註明的地方，所有結果都來自一台 SM-G9250 和一家台灣電信商。整晚待機還沒測過。

> **v1.0 請更新到 v1.1。** v1.0 少了一個音效修正，通話時聽筒、擴音和麥克風可能會一起沒聲音。在 v1.0 上直接安裝 v1.1 就可以，不用先還原。
>
> **插拔 SIM 卡前請先關機。** 開著機插拔會讀不到卡，飛航模式也不能切換，重開機才會恢復。

**VoLTE 和 Wi-Fi 通話是基於 One UI 9 修復的**，使用系統裡三星自己的 IMS。以 AOSP 為基礎的第三方系統沒有這些程式，不能直接使用；想嘗試的人請看 [AOSP 研究方向](docs/AOSP.zh-TW.md)。

## 機型

### 使用高通 MDM9635M 數據機的機型

刷機包在 SM-G9250 上實測。其他機型是同一種數據機，但核心裝置樹、韌體和音效設定不同，還要另外移植和測試，目前安裝程式會先停止，不會改動手機。

| 系列 | 型號 | 依據 |
|---|---|---|
| Galaxy S6 | SM-G9208 | 內部測試版已實測 SIM 卡、4G、VoLTE 通話，**還沒有公開的刷機包** |
| Galaxy S6 | SM-G9209 | 其他開發者的實機專案 |
| Galaxy S6 | SM-G9200、SM-G920V、SM-G920P、SM-G920R4 | 核心原始碼 |
| Galaxy S6（日本） | SC-05G | 核心原始碼 |
| Galaxy S6 edge | **SM-G9250** | **✅ 本專案實測** |
| Galaxy S6 edge | SM-G925V、SM-G925P、SM-G925R4 | 核心原始碼 |
| Galaxy S6 edge（日本） | SC-04G、SCV31、404SC | 核心原始碼 |
| Galaxy S6 edge+ | SM-G9280、SM-G928V、SM-G928P、SM-G928R4 | 核心原始碼 |
| Galaxy Note 5 | SM-N9200 | 核心原始碼、論壇使用者說法 |
| Galaxy Note 5 | SM-N920V、SM-N920P、SM-N920R4 | 核心原始碼 |

「核心原始碼」表示三星核心裡，該地區版本的裝置樹使用 `modem-mdm9x35`。原始碼只寫地區，沒有寫型號，**型號是我們依地區和電信商對應的，沒有逐一用實機確認**。日本版最早期的開發板（rev00）用三星數據機，之後的版本都是高通。沒列出的型號請先自己確認。

### ❌ 不支援：三星 Shannon 數據機的機型

這些機型的數據機是三星自己的 Shannon，不是高通，韌體、驅動和 RIL 都不同，**不可安裝**。同一支控制腳位在這些機型上是別的用途。

| 系列 | 型號 |
|---|---|
| Galaxy S6 | SM-G920F、G920FD、G920I、G920S、G920K、G920L、G920T、G920A、G920W8 |
| Galaxy S6 edge | SM-G925F、G925I、G925S、G925K、G925L、G925T、G925A、G925W8 |
| Galaxy S6 edge+ | SM-G928F、G928C、G928G、G928I、G928S、G928K、G928L、G928T、G928A、G928W8、G9287、G9287C |
| Galaxy Note 5 | SM-N920C、N920CD、N920G、N920I、N920S、N920K、N920L、N920T、N920A、N920W8、**N9208** |

型號很像，不要看錯：Note 5 的 **N9200 是高通，N9208 是三星**；S6 的 G9200 和 G9208 都是高通。

不確定時，在 TWRP 執行：

```bash
adb shell "ls /dev/block/platform/*/by-name | grep m9kefs"
```

看到 `m9kefs1`、`m9kefs2`、`m9kefs3` 就是高通數據機；沒有任何輸出，應該是三星數據機。這只能分辨數據機種類，不代表可以安裝。

## 文件

- [教學：從原廠韌體取出檔案、安裝、還原、從原始碼製作](docs/TUTORIAL.zh-TW.md)
- **開發者請先看**：[開發過程（整理版）](docs/DEVELOPMENT.zh-TW.md)，包含轉接程式的寫法（第 6.3 節）
- [詳細開發紀錄（依時間）](docs/DEVELOPMENT_LOG.zh-TW.md)，包含失敗的版本、判斷錯誤和查原因的過程
- [裝置樹（DTS）：用哪一份、改了什麼](docs/DEVICE_TREE.zh-TW.md)
- [想在以 AOSP 為基礎的系統上嘗試](docs/AOSP.zh-TW.md)

## 資料夾

| 位置 | 內容 |
|---|---|
| `src/adapt/` | RIL 轉接程式、通話聲音助手、語音設定和測試 |
| `src/ril/` | 兩個替代程式庫、原廠 RIL 載入測試 |
| `src/qmi/` | 唯讀的 QMI 查詢程式 |
| `src/pkg/` | 啟動設定和小修改 |
| `kernel/` | 核心修改（基於 garrett20090 的 CometKernel V1.3） |
| `tools/` | 取出原廠檔案、組合核心映像、產生刷機包 |
| `prebuilt/` | 編好的程式，附 `SHA256SUMS` |

## 這裡沒有附的東西

- 三星和高通的原廠程式與程式庫。請用 `tools/make_stock_zip.py` 從自己的韌體取出。
- 任何 IMEI、EFS 資料或簽名金鑰。

## 注意

- 不可用在三星數據機機型，見[機型](#機型)。
- 先備份 `m9kefs1`–`m9kefs3` 和 EFS。
- 這個壓縮檔是原始碼，**不能直接在 TWRP 刷**；要刷的是 `OneUI9.0_Mdm9635M_Patch.zip`。
- 自行承擔風險。

## 高通數據機通用核心

有 MDM9635M 數據機的 S6 和 S6 edge 共用同一份核心原始碼、設定和程式碼；每個機型編出的 `Image` 只差名稱裡的型號，但名稱是編譯時寫進去的，所以每個機型要各編一次。

- 每個機型仍然要用**自己的裝置樹**，裡面記錄螢幕、感測器和數據機接在哪裡。不可把 G9250 的 `boot.img` 刷到其他機型。
- 同一份 V1.3 原始碼編出的省電版核心在 SM-G9208 上能正常開機；含數據機的公開版**只在 SM-G9250 實測過**，SM-G9208 用的是內部測試版。
- Note 5 和 S6 edge+ 要用各自的設定另外編譯，三星數據機機型要用三星版。

核心原始碼裡的 `build_uranus.sh` 會依機型自動選擇設定和核心名稱。名稱裡有裝置型號和數據機型號（`9x35` 就是 MDM9635M，`SS333` 是三星 Shannon 333）。同一種數據機的機型，程式碼相同，只有名稱裡的型號不同：

| 指令 | 數據機 | 核心名稱 |
|---|---|---|
| `./build_uranus.sh SM-G9250 4` | 高通 | `3.10.108-CometKernel-V1.3-G9250-9x35` |
| `./build_uranus.sh SM-G920F 4` | 三星 | `3.10.108-CometKernel-V1.3-G920F-SS333` |

三星版**還沒有實機測過**，這裡的刷機包也不包含它。

## 感謝

- 核心：使用 **garrett20090** 的 **CometKernel V1.3** 核心＋**BanLeng** 新增高通數據機支援的版本。
- 核心名稱：**高通數據機通用核心**，手機上顯示 `3.10.108-CometKernel-V1.3-G9250-9x35`。
- 作者公開的 V1.2：<https://github.com/garrett20090/Cometkernel-7420>。本專案用的 V1.3 完整原始碼（已包含高通數據機支援）：[開發分支](https://github.com/BanLengs/Cometkernel-7420/tree/v1.3-mdm9635m)（目前最新，以後的修改也會放這裡）、[v1.0 固定版本](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m)（對應 v1.0 和 v1.1 刷機包，兩版核心相同，不會再變動），經 garrett20090 同意發佈。

## 授權

- 我們自己寫的程式、工具、設定和核心修改：**GPL-2.0**（GPL-2.0-only），全文見 [LICENSE](LICENSE)。可以使用、修改和散布，但散布時要用同樣的授權，並提供原始碼。
- `android.hardware.radio*` 程式庫（在刷機包裡）：來自 AOSP，Apache 2.0。
- 三星和高通的原廠檔案不在授權範圍內，也沒有附上。
- 來源說明見 [NOTICE.txt](docs/NOTICE.txt)。
