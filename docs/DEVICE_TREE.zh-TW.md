# 裝置樹（DTS）：我們用哪一份、改了什麼

[English](DEVICE_TREE.en.md)

裝置樹告訴核心：螢幕、感測器和數據機接在哪裡。這頁說明 SM-G9250 刷機包用的裝置樹，給想移植到其他機型的開發者參考。

## 用哪一份

**沒有從原始碼的 `.dts` 重新編譯。**用的是 UranusOS 的 G9250 `boot.img` 裡已經編好的裝置樹（DTB），再由 [`tools/make_boot.py`](../tools/make_boot.py) 修改數據機的部分。

它的名稱是 `Samsung ZERO-F LTE USA rev06 board based on Exynos7420(EVT1), mPOP`（`hw_rev` 10–11）。名稱寫美版 S6，但 SM-G9250 實機就是用這一份開機和測試的。

## 改了什麼

### 1. 打開 4 個節點

| 節點 | 屬性 | 值 |
|---|---|---|
| `/qcom,mdm1` | `compatible` | `qcom,ext-mdm9x35` |
| `/mdmpm_pdata` | `compatible` | `qcom,mdm-hsic-pm` |
| `/qcom,mhi` | `compatible` | `qcom,msm_pcie` |
| `/pcie0@155C0000` | `status` | `okay` |

我們的省電版核心映像把前三個改成 `xcom,…`、`pcie0` 改成 `fail`，讓驅動不載入，所以要改回來。

### 2. 不讓腳位控制器占住數據機的腳位

位置是 `/pinctrl@14870000`：

| 腳位 | 誰要用 | 從 `initial-state` 刪除 | 從 `sleep-state` 刪除 |
|---|---|---|---|
| `gpv6-1`、`gph1-2`、`gph1-3` | PCIe | 是 | 是 |
| `gpf2-1`、`gpf2-3` | `qcom,mdm1` | 是 | 否 |

這些腳位先被腳位控制器占住時，PCIe 不能重設，**手機第一次休眠後數據機就會斷線**。核心紀錄會出現：

```
pin gpv6-1 already requested by 14870000.pinctrl; cannot claim for 10ee0000.pcie0
```

原廠 G9250 的裝置樹沒有這些項目。如果有我們「關閉數據機」版加入的 `gpf5-0`、`gpf0-4`，也會從 `initial-state` 刪除。

### 3. 休眠時的腳位設定改回原廠值

| `sleep-state` 裡的腳位 | 屬性 | 原本 | 改成 |
|---|---|---|---|
| `gpf2-1` | `samsung,pin-con-pdn` | 2 | 3 |
| `gpf0-4` | `samsung,pin-pud-pdn` | 0 | 3 |

## 核心原始碼裡的 DTS

[核心原始碼](https://github.com/BanLengs/Cometkernel-7420/tree/v1.0-mdm9635m)的 `arch/arm64/boot/dts/`：

| 檔案 | 說明 |
|---|---|
| `G92X_00P.dts` | **不要用在高通機型。**名稱和 `hw_rev` 跟上面那份相同，但它引用 `G92X_modem.dtsi`，裡面是三星 SS333 數據機，沒有 `qcom,mdm1` |
| `G92X_universal.dts` | 給三星 Shannon 數據機的機型 |
| `exynos7420-zerolte_modem-mdm9x35.dtsi` | S6／S6 edge 高通數據機的節點，可以對照 |

## 移植到其他高通機型

1. 用**那支手機自己的裝置樹**當底，不要用 G9250 的 `boot.img`。
2. 確認裡面有 `qcom,ext-mdm9x35`。
3. 對照上面三個部分，逐項檢查節點和腳位。其他機型的腳位可能不同，不可以直接照抄。
4. `make_boot.py` 只接受「一個 `boot.img` 裡剛好一份裝置樹」的格式。原廠 `boot.img` 通常有好幾份（例如原廠 G9250 有 `ZERO LTE CHN TW` 的 rev00、rev06、rev07），要先修改工具。

除了 SM-G9250，其他機型我們都沒有實測。

## 看裝置樹的內容

把 `boot.img` 裡的裝置樹取出，再轉成文字（需要 `device-tree-compiler`）：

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

轉出來的 `.dts` 沒有原本的標籤名稱和註解，適合閱讀和比對。
