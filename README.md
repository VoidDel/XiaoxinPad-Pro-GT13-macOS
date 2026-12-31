<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 联想小新平板 Pro GT 13（TB378FC / `zhiyu`）原生 macOS 27.3.1 移植项目

[English](README.en.md) · [硬件适配与移植架构说明](docs/TB378FC-PORT.md) · [传感器包设计说明](docs/ZHIYU-SENSOR-PACK-DESIGN.md)

面向 **联想小新平板 Pro GT 13（Lenovo `TB378FC` / 代号 `zhiyu` / 骁龙 8 至尊版 `SM8750P` / Adreno 830v1）** 的原生 **macOS 27.3.1（`26C91` / `mac17j`）** 独立开源移植仓库（当前已同步上游 **`v1.2.0`**）。

本项目基于 [`onepluspad-2pro-macos` v1.2.0](https://github.com/yzddmr6/onepluspad-2pro-macos) 完整多板架构（Stage 0 → 板级 UEFI → UniXNU 触控启动菜单 → DarwinLoader → XNU + TurnipMetal 1.2.0 + Sm8750Gunyah 硬件虚拟化），并系统性整合了 [`zhiyu-macos`](https://github.com/PickaxeHit/zhiyu-macos)、[`tb378fc-ubuntu`](https://github.com/tb378fc/tb378fc-ubuntu)、[`legion-y700-gen4-macos`](https://github.com/chenyuhao0628/legion-y700-gen4-macos) 与 [`xiaoxin-gt13-tb378fc-macos`](https://github.com/liub33960-svg/xiaoxin-gt13-tb378fc-macos) 的 TB378FC 板级驱动及实机验证成果。

> **严格开源合规声明**：本仓库**不包含、不提交、不分发**任何 Apple 闭源系统文件（macOS / KDK / SDK）或联想 / 高通专有固件二进制文件（包括每台设备独立的 `IDENTITY.BIN`、`zhiyu-sensors.pack` 与 `persist`）。用户需通过 `tools/extract-zuxos-fw.py` 与 `drivers/soc/sensors/make-erhai-sensor-pack.py` 从本机或官方 ZUXOS 刷机包在本地提取固件与传感器包，并从 Apple 官方服务器获取 macOS 恢复镜像在本地组装。

---

## 真机实测状态（TB378FC 12GB + 512GB / ZUXOS 2.5 Android 17 双系统）

已在实机（Slot A 统一双系统：`boot_a` Stage 0 封装原厂 ZUXOS 2.5 Android 17 内核 + `macos_esp` + `macos_nvram` + `macos`）完成离线冷启动与日常功能验证（核心功能基于 `v1.1.0` + 电源/SOH 修复实机验证，现已同步上游 **`v1.2.0`** 并完成宿主机测试与全量构建验证）：

- **上游 `v1.2.0` 新增同步特性（已完成全量构建与宿主机测试，待实机复核）**：
  - **硬件虚拟化（Docker 与 Linux 虚拟机）**：接入 `Sm8750Gunyah`（通过 `DarwinLoader` 自动透传 UEFI/ABL FDT 中的 `gunyah-resource-manager`），搭配系统自带 `krunkit` 直接使用骁龙芯片原生虚拟化硬件运行 Docker 与 Linux 虚拟机（详见 [userland/virt/README.md](userland/virt/README.md)）；
  - **图形与外接显示**：升级 **TurnipMetal 1.2.0**（矩阵乘与大型画面加速），外接 2K/4K 显示器新增多档 HiDPI 清晰桌面（最高 3200×1800），支持更高压缩内存上限（14 GB 级大内存应用）；
  - **睡眠、屏幕键盘与非阻塞启动菜单**：修复无外设时误唤醒、沙盒应用（备忘录/Safari）与改键软件下的屏幕键盘兼容；TB378FC `Nt36536Protocol.h` 升级非阻塞 `nt36536_start_step()` 状态机，启动菜单出现即响应按键。
- **电源与 PD 充电采集修复（已实机验证）**：
  - 通过联想 HQ 私有 battmgr 属性（`0x60/47` 总输入电流 `IBUS` 与 `0x60/36` 真实健康度 `SOH`）配合高通 `qcom_battmgr` 真实电量计（`PbmDesign`/`PbmFull`/`PbmChargeCounter`），修复 PD/PPS 充电输入电流仅显示 0.01A、电池 SOC/SOH 与实际不符的问题。

- **A 槽统一双系统与一键互切（已实机验证）**：
  - 通过 `tools/boot-hook.py` 将 Stage 0 与 UEFI 封装进原厂 ZUXOS 2.5 `boot_a`（保留原厂 Android 17 内核与 AVB 版本属性）；
  - 修正 TB378FC 专属 `SDAM2` 持久化偏移：`[boot.stage0] sdam_offset = 0x64`（避开联想 XBL/ABL 冷重启清空 `0x50..0x51` 的行为），实测 **UniXNU 触控菜单一键切 Android 与重启回 macOS 双向直达**；
  - 进一次原厂安卓后自动置位 `slot-successful:a = yes`，彻底消除 A/B 槽 7 次启动计数上限，支持脱离电脑无限次冷启动。
- **核心系统与图形（已实机验证）**：
  - XNU `26C91`（191 个补丁，含 `v1.1.0` 8 核顺序启动、PAC 单进程恢复、EndpointSecurity / XProtect / 文本识别 OCR、PMIC 复位溯源）+ **TurnipMetal 1.1.0**（Adreno 830v1）；
  - `NativeUfs` 已启用 **WriteBooster**（`3 of 3 flags set`）与 4 路中断投递线程；`NativeRamBlock` 稳定挂载 255.23 GiB 持久化 APFS 数据盘。
- **显示、背光与输入（已实机验证）**：
  - CSOT NT36526 `3504×2190` 双 DSI DSC 1.2（60/90/120/144 Hz）、线性光 True Tone / Night Shift UCSC、`ZhiyuBacklight` 双路 AW99706B；
  - `ZhiyuTouch`（NT36526E 触控 + 手写笔 + 显示唤醒）与统一锁屏/桌面屏幕键盘（OSK）；
  - `ZhiyuKeyboard` + `ErhaiCoverHID`（QUP1 SE2 原厂磁吸 Pogo 键盘与原生多指触控板 + 键盘唤醒）；
  - `ErhaiButtons`（适配 TB378FC 反转音量键：PON RESIN=音量减、GPIO6=音量加，支持四向旋转自动翻转与 `电源键 + 音量减` 截屏）。
- **传感器包、旋转与自动亮度（已实机验证）**：
  - 实现并验证 TB378FC ESP 传感器包管线（`EFI/DARWIN/zhiyu-sensors.pack`，374 文件 / 556 KB，`/vendor/etc/sensors/config/json.lst` + 本机 `persist` 注册表），`Sm8750Sensors` 正常上线 `stk_stk6b9x` 环境光（自动亮度）与陀螺仪/加速度计（四向自动旋屏 + 磁吸键盘合盖状态）。
- **无线、蓝牙与音频（已实机验证）**：
  - `Sm8750Wifi` 修复联想 WCN7860 固件 `WLAN.GNG.1.0-03969.5` 的 `WMI_RSRC_CFG_FLAGS2_RX_PEER_METADATA_VERSION = V1A`（彻底消除关联首个 TX 帧触发 `ExIPC cause=600a` 崩溃），Wi-Fi 7 稳定关联收发；
  - `Sm8750Bluetooth`（`brhbtfw20.mbn` + H4 0 超时）稳定工作；
  - `ErhaiAudio` 4×4 Q14 MFC 混音修复 + 四路 `AW88480` 功放，四扬声器音频输出正常。
- **前后双摄 + VCM 对焦、ISP 与后置闪光灯（已实机验证）**：
  - `Sm8750Camera` 完整接入后置 `OV13B10`（13MP，CCI0 Master 0 `0x36`，`MCLK3 = 19.2 MHz`，TLMM GPIO 11 复位，CSIPHY5 `560 MHz`，`2104×1560` RAW10 30 fps，`GRBG`）+ `DW9807` VCM 对焦马达（`0x0c` 独立双字节写入）与前置 `GC08A8`（8MP，软件 I2C GPIO 117/118 `0x31`，`MCLK4 = 19.2 MHz`，CSIPHY1 `336 MHz`，`3264×2448` RAW10 24 MiB SMMU 双缓冲，`RGGB`）；
  - `ErhaiCameraIsp` 适配 TB378FC 横屏正向输出（`rear_isp_rotate180=0`、`front_isp_rotate180=0`），禁用一加专属镜头阴影表（`use_erhai_shading=0`），并加入高光裁切去饱和滚降消除白光过曝偏紫，前后摄实时预览与热切换均已实机通过；
  - `Sm8750Torch` 动态读取 `/chosen/erhai-torch` 板级通道掩码 `0x09`（PM8550 通道 `<1 4>`，APID 617）与 `200 mA` 电流上限，菜单栏 `60 / 100 / 160 / 200 mA` 四档手电筒与 `erhai-torch` 实机点亮/调光正常。
- **待继续接入 / 待真机复核项**：
  - `ZhiyuSdhc.h`（内置 microSD）与 `PersistMac.h`（内核直读 `persist` MAC）已有单元测试，待接入内核启动路径；
  - `installer.img` 本地传感器配置打包（[ZHIYU-SENSOR-PACK-DESIGN.md](docs/ZHIYU-SENSOR-PACK-DESIGN.md) PR 3）；
  - USB-C DP 外接屏 4K/5K 实机复核与磁吸合盖休眠策略（当前默认 `sm8750-policy-lid=0`）。

---

## 目标硬件与板级实现

| 子系统 | TB378FC（`zhiyu`）硬件规格 | 本仓库驱动与板级实现 |
| :--- | :--- | :--- |
| **SoC / CPU / 虚拟化** | 高通骁龙 8 至尊版（`SM8750P`，2P+6E 8 核，Gunyah 硬件虚拟化） | XNU 4 KiB 页 arm64e 内核（`v1.2.0`，含 EndpointSecurity / XProtect / OCR / 2× 压缩内存）+ `Sm8750Gunyah`（+ `krunkit` 运行 Docker/Linux VM）+ `Sm8750Thermal`（4 路 VADC 热敏通道：`usb 0x747`、`batt-conn 0x744`、`xo`、`skin`）+ `Sm8750Policy` |
| **GPU / 图形** | Adreno 830v1（`0x44050001`） | `Sm8750Gpu` + **TurnipMetal 1.2.0**（Metal 4 / 光追 / 网格着色器）+ `drivers/board/zhiyu/gpu/{ErhaiGpuInputs.h,StockFirmware.h}` |
| **内置屏幕** | 13.0" CSOT NT36526 `3504×2190`（`280×175 mm`），双 DSI 同步 | `Sm8750Dpu` + `NativeGopDisplay`：DSC 1.2（10 bpc / 8 bpp，slice `876×30`，`first_line_bpg_offset=13`，`rc_range_0_max_qp=8`），`60 / 90 / 120 / 144 Hz` 无缝切频，线性光 True Tone / Night Shift UCSC，HS 模式关屏序列，五档 16:10 HiDPI |
| **背光** | 双路 Awinic AW99706B（`0x76`：主 `i2c@888000` GPIO 8/9，从 `i2c@880000` GPIO 0/1，共享 HWEN GPIO 88） | `ZhiyuBacklight`（`drivers/board/zhiyu/backlight/`）：自动同步主从 `CFG2 (ILED_MAX)` 消除左右亮度差，12-bit `41..4095` 调光与 1% 防黑屏下限，接入系统亮度滑块与 ALS |
| **触控与手写笔** | Novatek NT36526E-THP SPI（`0xa90000`，GPIO 48..51，IRQ 162）+ 联想 AP501U 主动笔 | `ZhiyuTouch`（`drivers/board/zhiyu/touch/`）：动态解析 `novatek_ts_fw.bin` 头部，TB378FC trim ID `{0x15,*,*,0x23,0x65,0x03}`，10 指触控 + 4095 级压感手写笔 + `sm8750_display_input()` 唤醒 + 统一锁屏/桌面 OSK |
| **原厂磁吸键盘** | 联想 TB378FC 磁吸 Pogo 键盘与四指触控板（`VID 0x17ef / PID 0x62b2`） | `ZhiyuKeyboard`（`drivers/board/zhiyu/keyboard/`）+ `ErhaiCoverHID`：QUP1 SE2 UART2（`0xa88000`，SPI 355）@ `921600 8N1`，半双工 `tx-en` GPIO 29，供电 GPIO 81 / 霍尔检测 GPIO 31 / 唤醒 GPIO 87，PPP 转义校验 + 64B 旋转 XOR 解扰 + Mac Command/Option 映射 + 原生 MT2 触控板 + 显示唤醒 |
| **音频** | 四路 Awinic AW88480 扬声器（`i2c@a94000` GPIO 52/53，`0x35/0x34/0x36/0x37`，4-slot TDM0）+ WCD939x 双麦 | `ErhaiAudio`（`ZhiyuAw88480.cpp` + `Aw88480Tables.h` + 4×4 Q14 MFC `speaker_mix`）：四扬声器随屏幕四向旋转自动重映射左右声道 + WCD939x 双麦录音 + 可选 Hey Siri AOP HAL 插件 |
| **传感器** | `sensortek stk_stk6b9x` 环境光 + 加速度计/陀螺仪（ADSP SSC） | `Sm8750Sensors` + `SensorsLoad.c`：从 ESP 读取每机 `EFI/DARWIN/zhiyu-sensors.pack`（`json.lst` + 本机 `persist` 注册表），支持自动亮度与 `sm8750-rotated` 四向自动旋屏 |
| **前后双摄 + AF** | 前置 `GC08A8`（8MP，GPIO 117/118 `0x31`，CSIPHY1）+ 后置 `OV13B10`（13MP，CCI0 Master 0 `0x36`，CSIPHY5）+ `DW9807` VCM 对焦（`0x0c`） | `Sm8750Camera`（`Ov13b10Tables.h` / `Gc08a8Regs.h` / `LensMotor.h` + `ErhaiCameraIsp.h`）：纯高通 SPMI PMIC 供电、19.2 MHz XO MCLK、TLMM GPIO 11 复位、24 MiB SMMU 双缓冲、DW9807 独立双字节写入、横屏正向无倒置、高光防偏紫与共享 CSIPHY 电源轨 ON-only |
| **内置 microSD** | SM8750 SDHC2（`0x08804000`）+ BayHub BH201 电平转换器 | `ZhiyuSdhc.h`（`drivers/common/ramblock/`）：仅控制 `ldob9`（2.96V）、**严禁触碰后摄 `ldob8`**，GPIO 55 插拔检测，`0x260` bit24 外部反馈时钟（待接入启动路径） |
| **电源与护电池** | 12,000 mAh（标称 11,803 mAh）单芯电池，高通 `qcom_battmgr` + 联想 HQ 属性（原厂充电上限 `9.4 A`） | `ErhaiPower` + `ZhiyuChargeLimit.h`：隔离一加 SC8547A 电荷泵与 CPS8601，读取 HQ `0x60/47` 总输入电流与 `0x60/36` 健康度 `SOH` + QBG 真实电量计，支持 80% / 40–60% / 纯旁路供电与重启前停充保护 |
| **无线与存储** | WCN7860 Wi-Fi 7 + BT 5.4；256 GB / 512 GB UFS 4.0（17 个原厂保护区） | `Sm8750Wifi`（含联想 WMI `V1A` 修复 + AirDrop / 802.1X）+ `Sm8750AirLink` + `Sm8750Bluetooth`（`brhbtfw20.mbn` + H4）+ `NativeUfs`（WriteBooster + 4 路中断投递线程） |
| **USB-C & 外接屏** | WCD9390 USBSS（`i2c3` GPIO 44/45 `0x0e`，方向 GPIO 61） | `Sm8750UsbHost` + `Sm8750XhciHost` + `Sm8750Dp`（宽总线 2px/clk，支持 VBUS/UCSI 与 4K/5K DP 外接显示） |
| **手电筒与按键** | PM8550 后置闪光灯（通道 1+4，掩码 `0x09`，上限 200 mA）；PON RESIN=音量减、PM8550 GPIO6=音量加 | `Sm8750Torch` + `ErhaiButtons`（TB378FC 反转音量键 + 90°/180° 四向音量旋转 + `电源键 + 音量减` 截屏组合键） |
| **引导与双系统** | Stage 0（`sdam_offset = 0x64`）+ 板级 UEFI（`3504×2190`）+ UniXNU 触控启动菜单 | A 槽统一双启（Android 17 + macOS 27.3.1，支持扩展 Ubuntu）；严格锁定 LUN0 前 17 个联想保护分区（`proinfo..dataext_b`，`LBA 6..6365607`） |

---

## 快速开始

### 1. 运行宿主机全量自检与单元测试（无需平板或专有固件）

```bash
python3 tests/zhiyu/run_zhiyu_tests.py
```

该套件会依次验证：
1. `boards/zhiyu/` 板级契约与一加驱动隔离检查 + 开源合规检查（确保 `firmware/vendor/zhiyu/` 无专有二进制）；
2. 全部 12 个板级头文件生成器（DPU / 背光 / 触控 / Pogo 键盘 / 音频 / 麦克风 / 相机 / 电源 / Wi-Fi / 传感器 / 温控 / USB）；
3. 全部 14 套 C/C++17 `AddressSanitizer + UndefinedBehaviorSanitizer` 驱动与 ESP FAT32 传感器包加载单元测试；
4. Python 语法、传感器包打包测试与安装器集成检查；
5. 上游显示分辨率/缩放边界检查（`3504×2190`）。

### 2. 提取本机专有固件与传感器包（本地私有，严禁提交）

```bash
# 从官方 ZUXOS 刷机包提取固件与传感器配置（含 /vendor/etc/sensors/config）
python3 tools/extract-zuxos-fw.py \
  --images-dir /path/to/TB378_ZUXOS_Tool/image \
  --out firmware/vendor/zhiyu

# 结合本机 persist 分区的传感器校准注册表，生成放置于 ESP 的 EFI/DARWIN/zhiyu-sensors.pack
python3 drivers/soc/sensors/make-erhai-sensor-pack.py \
  --config-dir firmware/vendor/zhiyu/sensors \
  --persist-dir /path/to/extracted_persist/sensors/registry/registry \
  --out /path/to/deploy/zhiyu-sensors.pack
```

### 3. 构建与部署

默认构建目标已指向 `boards/zhiyu`（可通过 `tools/build --board-dir` 覆盖；宿主机若未开启 `/dev/kvm`，`image/apfs_vm.py` 会自动回退到多线程 QEMU TCG）：

```bash
python3 tools/build --help
```

将 Stage 0 与 UEFI 封装进原厂 A 槽 `boot_a.bin`（用于 A 槽统一双系统引导）：

```bash
python3 tools/boot-hook.py \
  --android /path/to/stock_boot_a.bin \
  --stage0 /path/to/macos-build/stage0.bin \
  --uefi /path/to/macos-build/boot-esp-persistent.img \
  -o /path/to/deploy/boot_a-hooked.img
```

> **刷机安全红线（必读）**：
> - **严禁触碰 LUN0 前 17 个联想保护分区**（`entry 1..17`，`LBA 6..6365607`：`proinfo`、`lenovolock`、`persist`、`super`、`dataext_a/b` 等）；
> - 务必在操作前备份本机原厂 `boot_a.bin`、`persist.bin` 与主/备 GPT；
> - 每次 `fastboot flash boot_a` 后会清除 `slot-successful:a` 标记并重置为 7 次尝试计数，**请在 UniXNU 菜单中点击一次 Android 进一次原厂安卓桌面**，安卓会自动将 `slot-successful:a` 置为 `yes` 以永久解除 7 次启动限制；
> - 重建或更新 `BOOT.BIN` 时，务必传入与本机 `macos` 分区容量严格一致的 `--data-seed`（避免数据盘种子不匹配），且刷写 `macos_esp` 必须使用 `tools/installer/sparse.py` 带正确 `first_lba` 编码后的稀疏镜像。

---

## 致谢与许可

本项目站在以下开源社区项目之上，完整第三方版权与许可证见 [LICENSE](LICENSE)、[LICENSES/](LICENSES/) 与 [NOTICE](NOTICE)：

- **[yzddmr6/onepluspad-2pro-macos](https://github.com/yzddmr6/onepluspad-2pro-macos)**（`v1.2.0`）及 **[TurnipMetal](https://github.com/yzddmr6/TurnipMetal)**（`v1.2.0`）—— 核心多板架构、SM8750 SoC 驱动、Gunyah 虚拟化、UEFI/UniXNU/DarwinLoader 引导链与平板安装器；
- **[PickaxeHit/zhiyu-macos](https://github.com/PickaxeHit/zhiyu-macos)** —— TB378FC（`zhiyu`）双 AW99706 背光、四路 AW88480、NT36526E 触控/手写笔、PersistMac 与固件提取工具；
- **tb378fc-ubuntu**（Linux 7.4 主线移植）—— TB378FC 精确设备树、NT36526 3504×2190 面板时序、原厂磁吸 Pogo 键盘协议、OV13B10/GC08A8/DW9807 相机与 SDHC2 BH201 硬件真值；
- **[chenyuhao0628/legion-y700-gen4-macos](https://github.com/chenyuhao0628/legion-y700-gen4-macos)** —— 联想 SM8750P 平台 `VirtualKbdHID`、动态 Novatek 固件头解析、GC08A8 传感器、SDHC2 与限充护电池设计；
- **[liub33960-svg/xiaoxin-gt13-tb378fc-macos](https://github.com/liub33960-svg/xiaoxin-gt13-tb378fc-macos)** —— TB378FC 真机 Stage 0 跳转与实机适配经验参考；
- **[UniXNU](https://github.com/UniXNU/UniXNU)** 与 SM8750 开源社区。
