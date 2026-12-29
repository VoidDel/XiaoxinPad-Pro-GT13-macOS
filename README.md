<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 联想小新平板 Pro GT 13（TB378FC / `zhiyu`）原生 macOS 27.3.1 移植项目

[English](README.en.md) · [硬件适配与移植架构说明](docs/TB378FC-PORT.md)

面向 **联想小新平板 Pro GT 13（Lenovo `TB378FC` / 代号 `zhiyu` / 骁龙 8 至尊版 `SM8750P` / Adreno 830v1）** 的原生 **macOS 27.3.1（`26C91` / `mac17j`）** 独立开源移植仓库。

本项目基于 [`onepluspad-2pro-macos` v1.0.1](https://github.com/yzddmr6/onepluspad-2pro-macos) 完整多板架构（Stage 0 → 板级 UEFI → UniXNU 触控启动菜单 → DarwinLoader → XNU + TurnipMetal），并系统性整合了 [`zhiyu-macos`](https://github.com/PickaxeHit/zhiyu-macos)、[`tb378fc-ubuntu`](https://github.com/tb378fc/tb378fc-ubuntu)、[`legion-y700-gen4-macos`](https://github.com/chenyuhao0628/legion-y700-gen4-macos) 与 `xiaoxin-gt13-tb378fc-macos` 的 TB378FC 全量板级驱动与实机验证成果。

> **严格开源合规声明**：本仓库**不包含、不提交、不分发**任何 Apple 闭源系统文件（macOS / KDK / SDK）或联想 / 高通专有固件二进制文件。用户需通过 `tools/extract-zuxos-fw.py` 从本机或官方 ZUXOS 刷机包提取自身设备固件，并从 Apple 官方服务器获取 macOS 恢复镜像在本地组装。

---

## 目标硬件与移植范围

| 子系统 | TB378FC（`zhiyu`）硬件规格 | 本仓库驱动与板级实现 |
| :--- | :--- | :--- |
| **SoC / CPU** | 高通骁龙 8 至尊版（`SM8750P`，2P+6E 8 核） | XNU 4 KiB 页 arm64e 内核 + `Sm8750Thermal`（4 路 VADC 热敏通道：`usb 0x747`、`batt-conn 0x744`、`xo`、`skin`）+ `Sm8750Policy` 深度睡眠 |
| **GPU / 图形** | Adreno 830v1（`0x44050001`） | `Sm8750Gpu` + `TurnipMetal`（Metal 4 / 光追 / 网格着色器）+ `drivers/board/zhiyu/gpu/{ErhaiGpuInputs.h,StockFirmware.h}` |
| **内置屏幕** | 13.0" CSOT NT36526 `3504×2190`（`280×175 mm`），双 DSI 同步 | `Sm8750Dpu` + `NativeGopDisplay`：DSC 1.2（10 bpc / 8 bpp，slice `876×30`，`first_line_bpg_offset=13`，`rc_range_0_max_qp=8`），`60 / 90 / 120 / 144 Hz` 无缝切频，HS 模式关屏序列，五档 16:10 HiDPI |
| **背光** | 双路 Awinic AW99706B（`0x76`：主 `i2c@888000` GPIO 8/9，从 `i2c@880000` GPIO 0/1，共享 HWEN GPIO 88） | `ZhiyuBacklight`（`drivers/board/zhiyu/backlight/`）：自动同步主从 `CFG2 (ILED_MAX)` 消除左右亮度差，12-bit `41..4095` 调光与 1% 防黑屏下限，接入系统亮度滑块与 ALS |
| **触控与手写笔** | Novatek NT36526E-THP SPI（`0xa90000`，GPIO 48..51，IRQ 162）+ 联想 AP501U 主动笔 | `ZhiyuTouch`（`drivers/board/zhiyu/touch/`）：动态解析 `novatek_ts_fw.bin` 头部（适配多版 ZUXOS），TB378FC trim ID `{0x15,*,*,0x23,0x65,0x03}`，10 指触控 + 4095 级压感手写笔（仅触屏触发 50ms 提频），内置免权限 `VirtualKbdHID`（`0x1af4:0x4b42/4b43`） |
| **原厂磁吸键盘** | 联想 TB378FC 磁吸 Pogo 键盘与四指触控板（`VID 0x17ef / PID 0x62b2`） | `ZhiyuKeyboard`（`drivers/board/zhiyu/keyboard/`）：QUP1 SE2 UART2（`0xa88000`，SPI 355）@ `921600 8N1`，半双工 `tx-en` GPIO 29（`450 us`），供电 GPIO 81 / 霍尔检测 GPIO 31 / 唤醒 GPIO 87，PPP 转义校验 + 64B 旋转 XOR 解扰 + Mac Command/Option 映射 + 四指原生触控板 + LED/FnLock 同步 |
| **音频** | 四路 Awinic AW88480 扬声器（`i2c@a94000` GPIO 52/53，`0x35/0x34/0x36/0x37`，4-slot TDM0）+ WCD939x 双麦 | `ErhaiAudio`（`drivers/soc/audio/ZhiyuAw88480.cpp` + `Aw88480Tables.h`）：四扬声器随屏幕四向旋转自动重映射左右声道 + WCD939x 双麦立体声录音（`AMIC1`/`AMIC4`，1800 mV） |
| **前后双摄 + AF** | 前置 `GC08A8`（8MP，CCI1 `0x31`，CSIPHY1）+ 后置 `OV13B10`（13MP，CCI0 `0x36`，CSIPHY5）+ `DW9807` VCM 对焦（`0x0c`） | `Sm8750Camera`（`Gc08a8.h` / `Ov13b10.h` / `Dw9807Vcm.h`）：纯高通原厂 SPMI PMIC 供电（`ldob10/ldob7/ldoi1`、`ldob10/ldob8/ldob11`、`ldob16`），DW9807 独立双字节 MSB/LSB 写入与静音回位，共享 CSIPHY 电源轨严格 ON-only |
| **内置 microSD** | SM8750 SDHC2（`0x08804000`）+ BayHub BH201 电平转换器 | `ZhiyuSdhc.h`（`drivers/common/ramblock/`）：仅控制 `ldob9`（2.96V）、**严禁触碰后摄 `ldob8`**，GPIO 55 高电平插拔检测，`0x260` bit24 外部反馈时钟，4 mA 驱动强度 + 256 KiB 块传输，跳过 50 MHz CMD6 稳跑 25 MHz |
| **电源与护电池** | 11,803 mAh 单芯电池，高通标准 `qcom_battmgr`（原厂充电上限 `9.4 A`） | `ErhaiPower` + `ZhiyuChargeLimit.h`：彻底隔离一加 SC8547A 电荷泵与 CPS8601，白名单放行 `PBM_OP_BATTERY_SET (0x31) prop=10`，支持 80% / 40–60% / 纯旁路供电，带 2A 涓流防覆写、10% 低电恢复、45°C 过温与关机恢复保护 |
| **无线与存储** | WCN7860 Wi-Fi 7 + BT 5.4；256 GB UFS 4.0（17 个原厂保护区） | `Sm8750Wifi`（默认 `ps=0` 防断网）+ `Sm8750AirLink`（AirDrop）+ `Sm8750Bluetooth` + `NativeUfs`（`PersistMac.h` 只读读取 `persist` 分区原厂 MAC） |
| **USB-C & 外接屏** | WCD9390 USBSS（`i2c3` GPIO 44/45 `0x0e`，方向 GPIO 61） | `Sm8750UsbHost` + `Sm8750XhciHost` + `Sm8750Dp`（宽总线 2px/clk，支持 4K/5K DP 外接显示与 DP0 音频） |
| **手电筒与按键** | PM8550 后置闪光灯（通道 1+4，掩码 `0x09`，上限 200 mA）；PON RESIN=音量减、PM8550 GPIO6=音量加 | `Sm8750Torch` + `ErhaiButtons`（已按 TB378FC 反转音量键映射） |
| **引导与多系统** | Stage 0 + 板级 UEFI（`boards/zhiyu/uefi.patch` 3504×2190）+ UniXNU 触控启动菜单 | 支持 Android / Ubuntu / macOS 多系统共存；严格锁定 LUN0 前 17 个联想保护分区（`proinfo..dataext_b`，`LBA 6..6365607`） |

---

## 快速开始

### 1. 运行宿主机全量自检与单元测试（无需平板或专有固件）

```bash
python3 tests/zhiyu/run_zhiyu_tests.py
```

该套件会依次验证：
1. `boards/zhiyu/` 板级契约与一加驱动隔离检查 + 开源合规检查（确保 `firmware/vendor/zhiyu/` 无专有二进制）；
2. 全部 12 个板级头文件生成器（DPU / 背光 / 触控 / Pogo 键盘 / 音频 / 麦克风 / 相机 / 电源 / Wi-Fi / 传感器 / 温控 / USB）；
3. 全部 9 套 C++17 `AddressSanitizer + UndefinedBehaviorSanitizer` 驱动宿主机单元测试；
4. Python 语法与构建工具链集成检查；
5. 上游显示分辨率/缩放边界检查（`3504×2190`）。

### 2. 从本机或官方 ZUXOS 包提取专有固件（本地私有，严禁提交）

```bash
python3 tools/extract-zuxos-fw.py \
  --images-dir /path/to/TB378_ZUXOS_2.0.10.252_Tool/image \
  --out firmware/vendor/zhiyu
```

### 3. 构建与安装

默认构建目标已指向 `boards/zhiyu`（可通过 `tools/build --board-dir` 覆盖）：

```bash
python3 tools/build --help
```

> **刷机安全红线（必读）**：
> - **严禁触碰 LUN0 前 17 个联想保护分区**（`entry 1..17`，`LBA 6..6365607`：`proinfo`、`lenovolock`、`persist`、`super`、`dataext_a/b` 等）；
> - **双系统请完整保留原厂安卓所在槽位**，务必先在临时 Root（如 DSU GSI）下备份 GPT 与关键分区；
> - 公开社区目前无 `TB378FC` 签名 9008（EDL）Firehose 引导文件，所有内核与启动镜像改动应先经 `fastboot boot` 免刷验证后再写入启动分区。

---

## 致谢与许可

本项目站在以下开源社区项目之上，完整第三方版权与许可证见 [LICENSE](LICENSE)、[LICENSES/](LICENSES/) 与 [NOTICE](NOTICE)：

- **[yzddmr6/onepluspad-2pro-macos](https://github.com/yzddmr6/onepluspad-2pro-macos)**（`v1.0.1`）及 **[TurnipMetal](https://github.com/yzddmr6/TurnipMetal)** —— 核心多板架构、SM8750 SoC 驱动、UEFI/UniXNU/DarwinLoader 引导链与平板安装器；
- **[PickaxeHit/zhiyu-macos](https://github.com/PickaxeHit/zhiyu-macos)** —— TB378FC（`zhiyu`）双 AW99706 背光、四路 AW88480、NT36526E 触控/手写笔、PersistMac 与固件提取工具；
- **tb378fc-ubuntu**（Linux 7.4 主线移植）—— TB378FC 精确设备树、NT36526 3504×2190 面板时序、原厂磁吸 Pogo 键盘协议、OV13B10/GC08A8/DW9807 相机与 SDHC2 BH201 硬件真值；
- **[chenyuhao0628/legion-y700-gen4-macos](https://github.com/chenyuhao0628/legion-y700-gen4-macos)** —— 联想 SM8750P 平台 `VirtualKbdHID`、动态 Novatek 固件头解析、GC08A8 传感器、SDHC2 与限充护电池设计；
- **[UniXNU](https://github.com/UniXNU/UniXNU)** 与 SM8750 开源社区。
