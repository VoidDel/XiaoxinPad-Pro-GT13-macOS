<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 联想小新平板 Pro GT 13（TB378FC / `zhiyu`）macOS 移植架构与硬件对照

## 1. 仓库分层

- `boards/zhiyu/` — TB378FC 唯一硬件真值：
  - `board.toml`：全机硬件参数、电源轨、引脚、按键、保护分区表与启动链配置
  - `gop.toml`：`3504×2190`（`280×175 mm`，stride `14016`）开机帧缓冲与无 RGB 光感标记
  - `zhiyu.dts`：8GB / 12GB 通用设备树（含 `ramoops@c2000000` 4 MiB 安全区域）
  - `modules.toml`：严格隔离一加专属模块（屏蔽 `ErhaiPump` / `ErhaiPenCharger` / `ErhaiKeyboard`），绑定 `ZhiyuBacklight` / `ZhiyuTouch` / `ZhiyuKeyboard`
  - `status-profile.json5`：状态栏与硬件控制配置
  - `vendor-firmware.toml`：ZUXOS 专有固件校验清单
  - `uefi.patch`：板级 UEFI SMBIOS（`Lenovo / Xiaoxin Pad Pro GT 13 / TB378FC`）与 `3504×2190` GOP 补丁
- `drivers/board/zhiyu/` — TB378FC 板级专属驱动：
  - `backlight/`：`ZhiyuBacklight`（双 AW99706B，`Aw99706Logic.h` + `ZhiyuBacklight.cpp` + `generate.py`）
  - `touch/`：`ZhiyuTouch`（NT36526E-THP + AP501U 4095 压感笔 + `Nt36536FwHeader.h` 动态固件头解析 + 免权限 `VirtualKbdHid.h`）
  - `keyboard/`：`ZhiyuKeyboard`（联想磁吸 Pogo 键盘与四指触控板，`LenovoPogoProtocol.h` + `ZhiyuPogoSession.h` + `ZhiyuKeyboard.cpp`）
  - `gpu/`：`ErhaiGpuInputs.h` + `StockFirmware.h`（Adreno 830v1 `0x44050001` 与联想 ZAP 固件摘要）
- `drivers/soc/` & `drivers/common/` — SM8750 通用驱动上的 TB378FC 适配：
  - `drivers/soc/audio/ZhiyuAw88480.cpp` + `Aw88480Tables.h`：四路 AW88480 SmartPA（PID `0x2418`）
  - `drivers/soc/display/`：`Nt36526Panel.h`、`board-header.py`（10 bpc DSC 1.2 RC 参数 + `kPanelOffHs`）与 `DpuCold.h`（HS 模式发送 `0x28`/`0x10`）
  - `drivers/soc/camera/`：`Gc08a8.h` / `Ov13b10.h` / `Dw9807Vcm.h`（双摄与 DW9807 独立双字节 MSB/LSB 对焦）
  - `drivers/common/ramblock/ZhiyuSdhc.h`：SDHC2 BayHub BH201 microSD（严格仅控 `ldob9`，禁触后摄 `ldob8`）
  - `drivers/soc/power/ZhiyuChargeLimit.h`：TB378FC `9.4 A` 限充与纯旁路供电状态机
  - `drivers/soc/wifi/`：默认 `ERHAI_WIFI_DEFAULT_PS=0` 防止 WCN7860 省电断流
  - `drivers/soc/ufs/PersistMac.h`：LUN0 `persist` 分区只读 ext4 解析，共享原厂 Wi-Fi/蓝牙 MAC

## 2. 硬件隔离红线与防变砖约束

1. **LUN0 前 17 个联想保护分区（`LBA 6..6365607`）严禁写入**：`proinfo`、`lenovolock`、`lenovocust`、`lenovoraw`、`ssd`、`persist`、`misc`、`keystore`、`frp`、`super`、`vbmeta_system_{a,b}`、`metadata`、`rawdump`、`pstoredump`、`dataext_{a,b}`。所有多系统分区必须从 `userdata`（`LBA >= 6365608`）切分。
2. **禁止混入非本机板级硬件**：禁止启用一加 `SC8547A` 快充电荷泵、`CPS8601` 笔充、`ErhaiKeyboard`、Y700 外置 `WL2868C` 相机供电或 `13 A` 充电恢复上限。
3. **后摄与 TF 卡电源轨隔离**：`ldob8`（2.8V）专供后摄 `OV13B10 AVDD`，`ZhiyuSdhc` 仅允许操作 `ldob9`（2.96V）；共享 CSIPHY 电源轨（`ldog3`/`ldof1`/`ldoi3`）严格遵守 ON-only 原则以免干扰 WCN7860 Wi-Fi。
4. **8GB / 12GB 通用内存布局**：`ramoops` 固定置于 `0xc2000000`（4 MiB），不使用 16GB 机型专属高端 `ramoops` 地址。
