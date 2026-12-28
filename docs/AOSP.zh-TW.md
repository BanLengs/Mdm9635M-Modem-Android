# 想在以 AOSP 為基礎的系統上嘗試

[English](AOSP.en.md)

這份適用各種**以 AOSP 為基礎的第三方系統**，例如 LineageOS、crDroid、Pixel 風格的系統，或自己編譯的 AOSP，不限定哪一個，也不限定 Android 版本。底層做法相同，差別主要在 Android 版本和該系統自己的修改。

我們希望這個專案也能支援 AOSP，歡迎開發者移植和測試。

**我們沒有在任何 AOSP 系統上測過。**以下是依程式相依關係整理的研究方向，不保證能用。

## 先知道：VoLTE 和 Wi-Fi 通話是基於 One UI 9 修復的

本專案的 VoLTE 和 Wi-Fi 通話使用 One UI 9 系統裡**三星自己的 IMS**：

- `com.sec.imsservice`：VoLTE 登入和通話。
- `com.sec.epdg` 和 `eris`：Wi-Fi 通話的加密通道。
- `libril_sem.so`、`ISehRadio`：三星自己的電話介面。

我們修的是它們和舊高通數據機之間的部分。以 AOSP 為基礎的系統沒有這些程式，所以**刷機包不能直接安裝**。

## 可以拿去用的部分

| 部分 | 檔案 | 在 AOSP 上 |
|---|---|---|
| 核心：數據機、MHI、PCIe、休眠 | [核心原始碼](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m)、`kernel/uranus_mdm9635m.patch` | 可以參考，需要同一份 3.10 核心，系統也要能搭配這個舊核心 |
| 數據機啟動、EFS 副本 | `src/pkg/zz_uranus_mdm.rc`、`uranus_modem.sh` | 要改服務設定和 SELinux 規則 |
| QMI 通道 | `src/pkg/zz_uranus_qmux.rc`、`src/qmi/` | 可以先用查詢程式確認數據機有回應 |
| 保護（不寫 EFS、不重設數據機） | `src/adapt/guard.inc` | **請保留** |
| 舊 RIL 的資料格式 | `src/adapt/conv.c` | 原廠那一側可以沿用，系統那一側要重寫 |
| 通話聲音（CSD） | `src/adapt/callsound.c` | 數據機端可以沿用，要自己接上音效程式 |
| VoLTE 優先設定 | `src/adapt/voicedomain.c` | 可以沿用 |

## 建議的順序

1. **數據機上線**：先做到 `/sys/bus/msm_subsys/devices/subsys0/state` 是 `ONLINE`，而且休眠後不斷線。
2. **QMI**：用 `src/qmi/qmuxd_query.c` 查到數據機版本。
3. **原廠 RIL 能載入**：用 `src/ril/loadtest.c`，先不接 Android。
4. **接上 Android 電話系統**：以 AOSP 的 `hardware/ril` 為基礎，或自己寫 AIDL 的 radio 服務，把 `conv.c` 系統那一側換成 AOSP 的格式。依序做 SIM 卡、註冊、訊號、簡訊、上網。
5. **通話**：GSM／3G 通話不需要 IMS，但當地要還有 2G／3G 網路。
6. **VoLTE**：見下一節。
7. **Wi-Fi 通話**：最後再做。

## 可以用在 Android 17 以外的版本嗎？

原理上可以，但**我們只完整測過 Android 17（One UI 9）**：

- **核心、數據機啟動、QMI**：不綁 Android 17，但系統要能搭配這個 3.10 核心。
- **電話系統轉接**：和 Android 版本有關，見下表。編好的 `uranus_rild` 是照 One UI 9 的資料格式寫的，不可直接拿到其他版本用，要核對格式並重新編譯。
- **其他 One UI 版本**：同樣有三星的電話介面和 IMS，可能比 AOSP 接近，但版本不同，格式也可能不同，要逐項核對。

## 不同 Android 版本要接的電話介面

| Android 版本 | 系統使用的介面 | 要做的事 |
|---|---|---|
| 7 以前 | `rild` 直接載入 RIL | 和原廠 RIL 的年代最接近，格式差異可能最少，但仍要核對 |
| 8–12 | HIDL `IRadio` 1.0–1.6 | 用該版本的 `hardware/ril`，再轉換格式 |
| 13 以後 | AIDL `android.hardware.radio.*` | 要寫 AIDL 服務，或看該系統是否還接受 HIDL |

本專案接的是 One UI 9 的 HIDL 1.4 外殼。越新的 Android 對舊核心的要求也越多，要先確認系統能在 3.10 核心上正常開機。

## VoLTE

AOSP 只有 IMS 的介面，**沒有可以直接用的 VoLTE 程式**。可以研究的方向：

- **自己寫或移植一個 `ImsService`**：介面說明在 [Android 官方文件](https://source.android.com/docs/core/connect/ims)，AOSP 也有測試用的 `ImsTestService`。
- **移植三星的 IMS**：[android_samsung_imsservice](https://github.com/jameskdev/android_samsung_imsservice) 的作者在 Galaxy A21s 的 LineageOS 18.1 上做到 VoLTE。那支手機的硬體不同，只能當參考；三星程式的授權也要自己確認。
- **高通的 IMS 很可能不適用**：這顆數據機列出的 32 種 QMI 服務裡，沒有 IMS 專用的 IMSS、IMSP、IMSA。

不管用哪一種，RIL 都要提供這些（我們修過的關卡，見[開發過程](DEVELOPMENT.zh-TW.md)第 7 節）：

- 告訴系統網路支援 VoLTE（VoPS）。
- IMS 專用連線，並取得伺服器位址（P-CSCF）；原廠 RIL 只在連線種類是 2 的時候才會問。
- SIM 卡驗證（指令 125）。
- 目前基地台的資訊（指令 109）。
- 通話聲音走數據機的 CSD 服務，接收和傳送都用 16000 Hz。

## Wi-Fi 通話

- AOSP 有自己的 [Iwlan](https://android.googlesource.com/platform/packages/services/Iwlan) 服務，可以建立到電信商的加密通道，不需要三星的 `com.sec.epdg`。它還是要搭配能用的 `ImsService`。
- 核心要有 IPsec（XFRM、ESP）和通道介面。3.10 核心很舊，新版 Android 的網路程式可能用到它沒有的功能，我們遇過 `NETLINK_EXT_ACK`。
- 開飛航模式時，RIL 要回答「沒有註冊」，不要回錯誤。

## 回報測試結果

請在 GitHub 的 Issues 回報，成功或失敗都有幫助。請寫：

- 手機完整型號、系統名稱和 Android 版本、使用的核心。
- 做到上面「建議的順序」第幾步，停在哪裡。
- 相關紀錄。貼上前請先刪除電話號碼、IMEI、IMSI、簡訊內容和基地台編號。

## 其他起點

- [samsungexynos7420](https://github.com/samsungexynos7420)：社群維護的 Exynos 7420 裝置檔，以 LineageOS 為主，其他 AOSP 系統通常也能拿來修改。我們沒有測過，也沒有確認是否支援高通數據機機型。

開始前一定要備份 `m9kefs1`–`m9kefs3` 和 EFS。**測試時不可撥緊急電話。**
