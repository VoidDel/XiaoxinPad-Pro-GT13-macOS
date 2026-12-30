<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# TB378FC（`zhiyu`）传感器配置包提取、生成与 ESP 部署设计提案

## 1. 问题定义与端到端价值 / 1. Problem Statement & End-to-End Impact (Gap)

在 Lenovo Xiaoxin Pad Pro GT 13（`TB378FC` / `zhiyu`，SM8750P）原生 macOS 27.3.1 桌面上，**屏幕自动旋转与自动亮度均无法工作**。

### 实测证据（真机 `COM4` 内核启动日志）

`Sm8750Sensors`、`sm8750-rotate=3`、`sm8750-rotated` 用户态守护进程以及触控旋转接口 `erhai-touch-rotation` 均已正常启动，ADSP（`ErhaiAdsp`）正常进入 `stage 20 up 1` 并广播 `SNS service 0x190`，但传感器驱动因 ESP 缺少传感器配置包而拒绝启动 FastRPC 文件服务：

```text
Sm8750Sensors: start: sm8750-sensors=4 delay=0 settle=0 bank=3 smmu=1 rpc-pa=0x9d200000 nopack=0 channel=1 log=1
Sm8750Sensors: level 4: als=1 rotate=1 accel-hz=10 accel-batch=0 axes=a+y+x+z; follows sm8750-rotate=3 sm8750-rotate-test=0
...
Sm8750Sensors: pack: no pack (EFI/DARWIN/zhiyu-sensors.pack on the ESP)
Sm8750Sensors: file service: not started without a valid pack (no pack (EFI/DARWIN/zhiyu-sensors.pack on the ESP)); sm8750-sensors-nopack=1 serves an empty one
...
Sm8750Sensors: dsp: stage 20 up 1 fatal 0/0 link 0 charger_pd 0x1fffffff gen 1
Sm8750Sensors: SNS service 0x190: announced at node 5 port 25 instance 0x1 (generation 1)
Sm8750Sensors: sns: lookup answered type=registry found=0
Sm8750Sensors: sns: lookup answered type=accel found=0
Sm8750Sensors: sns: lookup answered type=gyro found=0
Sm8750Sensors: sns: lookup answered type=mag found=0
Sm8750Sensors: sns: lookup answered type=ambient_light found=0
Sm8750Sensors: sns: lookup answered type=proximity found=0
```

由于 `accel found=0` 且 `ambient_light found=0`，`Sm8750Sensors` 不会发布方向边沿属性（`sm8750-sensors-edge` / `sm8750-sensors-seq`）或光感事件，导致自动旋转和自动亮度端到端失效。

### 端到端前提缺口

当前仓库中，从 ZUXOS 原厂固件提取传感器配置到写入 `macos_esp:EFI/DARWIN/zhiyu-sensors.pack` 的整条链路在多个模块间断裂：

1. **固件提取与安装器输入格式脱节**：`tools/extract-zuxos-fw.py:205-248,352-356` 将提取的传感器文件直接打成 `firmware/vendor/zhiyu/sensors/sm8750-sensors.pack` 后丢弃原始目录，但没有任何构建或安装脚本消费 `sm8750-sensors.pack`；而 `tools/installer/sensors.py:15,76` 期望 `firmware/vendor/zhiyu/sensors/` 为未打包的配置目录。
2. **打包器硬编码一加（`erhai`）目录布局**：`drivers/soc/sensors/make-erhai-sensor-pack.py:92-97` 硬编码 `sns_reg.conf` 与 `odm-config/json_list`，导致 `zhiyu` 调用 `sensors.build()` 时失败。
3. **宿主机安装器缺少配置目录时未优雅降级**：`tools/installer/sensors.py:76` 的 `shutil.copytree(ROM, ...)` 抛出 `FileNotFoundError`（`OSError`），而 `tools/installer/main.py:726` 仅捕获 `(RuntimeError, ValueError, tarfile.TarError)`，导致安装/更新直接中断。
4. **平板端安装镜像无法携带本地提取的传感器配置**：`tools/installer-build:28,498-509` 通过 `product_cache.sources()`（`git ls-files --cached --others --exclude-standard`）打包 `firmware/vendor/zhiyu`，而 `.gitignore:8` 忽略 `firmware/vendor/zhiyu/*`，导致 `installer.img` 永远不含 `sensors/`。

## 2. 行为参照与根因边界 / 2. Reference Specification & Root-Cause Origin

### 参照依据

- **Qualcomm SM8750（Pakala）SEE / `sns_registry` 文件接口**：ADSP 传感器 PD 通过 FastRPC `apps_std` 读取 `/vendor/etc/sensors/sns_reg_config`、`/vendor/etc/sensors/config/**`（以及可选的 `/odm/etc/sensor/config/**`）、`/mnt/vendor/persist/sensors/registry/**` 与 `/sys/devices/soc0/*`。
- **Linux `qcom_socinfo` 参照**：`tools/installer/sensors.py:19-47` 遵循 Linux `drivers/soc/qcom/socinfo.c`（例如 `QRD = 11` 的 subtype 0 为 `"QRD"`，而非 `tools/extract-zuxos-fw.py:55-62` 中硬编码的 `"Unknown"`）。
- **板级单源契约**：`boards/zhiyu/board.toml:563-564` 定义 `esp_label = "macos_esp"`、`esp_path = "EFI/DARWIN/zhiyu-sensors.pack"`，经 `drivers/soc/sensors/board-header.py:39` 生成 `SL_PATH`。

### 编码前必须补齐的一手 TB378FC 硬件/固件事实（当前阻塞项）

在修改打包器与加载器逻辑前，需在真实 TB378FC ZUXOS 线刷镜像或 Android 环境下只读核实以下 4 项事实（不得以一加 `erhai` 的 `pins/sensors.lock.toml` 替代）：

1. **真实 `sns_reg_config` 内容**：读取 TB378FC `super_7.img:/etc/sensors/sns_reg_config`（或 Android `/vendor/etc/sensors/sns_reg_config`），确认它实际引用 `/vendor/etc/sensors/config/json.lst`、`dir=` 目录扫描，还是也引用了独立 `odm` 分区中的 `/odm/etc/sensor/config/**`。
2. **`odm` 分区核查**：确认 ZUXOS 的 `super` 逻辑分区（含 `odm` 子镜像）中是否存在任何 `/odm/etc/sensor*` 配置；若存在，需明确提取来源。
3. **符号链接核查**：确认 `/vendor/etc/sensors/config/**` 中是否存在符号链接（`debugfs rdump` 会保留符号链接，而 `drivers/soc/sensors/make-erhai-sensor-pack.py:72` 显式拒绝符号链接）。
4. **真机 `persist` 与 `soc0` 核查**：确认 TB378FC 的 `/dev/disk/by-partlabel/persist`（`sensors/registry/registry/`）和 `installer-device sensors` 读取的 `soc_id` / `hardware_platform` / `hardware_platform_subtype` / `platform_version` 是否满足 `tools/installer/sensors.py:32-65` 与 `make-erhai-sensor-pack.py:100-108` 的校验条件。

### 归属层与同类漂移核查

- `tools/extract-zuxos-fw.py:55-62,205-248,260-280,352-356`：重复实现了 `SSCPACK1` 打包器（违反 Rule 4），硬编码了错误的 `SOC0_QRD.platform_subtype`，且 `pack_addon` 遍历整个 `firmware/vendor/zhiyu/` 并限制路径长度 `<= 160` 字节，解包大量传感器配置时需明确其范围边界。
- `drivers/soc/sensors/make-erhai-sensor-pack.py:92-97`：唯一权威的 `SSCPACK1` 生成器，当前仅接受 `erhai` 布局（`sns_reg.conf` + 必选 `odm-config/json_list`）。
- `drivers/soc/sensors/Sm8750Sensors/SensorsLoad.c:60` 与 `SensorsLoad.h:23`：`SL_HAS_JSON_LIST` 仅检查 `/odm/etc/sensor/config/json_list`，与 `Sm8750Sensors.cpp:444` 的 `"json.lst"` 日志命名不一致。
- `tools/installer/sensors.py:15-17`：硬编码 `ROM` 与 `PACK`，未从 `tools/board.py` 派生。
- `tools/installer/main.py:726`：未捕获 `OSError`（`FileNotFoundError`）。
- `tools/installer-build:28,498-509` 与 `.gitignore:8`：开源合规要求不向 Git 提交专有固件，但 `installer-build` 依赖 `git ls-files` 导致本地提取的 `firmware/vendor/zhiyu/sensors/` 无法进入本地构建的 `installer.img`（或需明确本地/离线安装路径如何获取传感器配置）。
- `tools/build-support/prebuilt.py:67`：`FORBIDDEN_MARKERS` 仅拦截 `'erhai-sensors.pack'`，未拦截 `'zhiyu-sensors.pack'`。
- 测试配置漂移：
  - `drivers/soc/sensors/Sm8750Sensors/tests/run-host-tests.py:73` 与 `tests/load.c:37,41` 硬编码 `erhai-sensors.pack`，与 `boards/zhiyu/board.toml` 的 `SL_PATH` 冲突；
  - `tests/host-tests.toml:1997`（`sensors-core-host`）仍监听不存在的 `boards/erhai/board.toml`；
  - `tests/installer/test_tablet.py:535` 硬编码 `'EFI/DARWIN/erhai-sensors.pack'`。

## 3. 最小架构机制与接口契约 / 3. Minimal Architecture & Interface Contract

### 核心原则

- **单路径、单一打包实现（Rules 3 & 4）**：`drivers/soc/sensors/make-erhai-sensor-pack.py` 作为仓库唯一的 `SSCPACK1` 生成器；删除 `tools/extract-zuxos-fw.py` 中的重复 `build_sscpack1()` 与硬编码 `SOC0_QRD`。
- **不引入无依据的目录猜测或兼容分支（Rules 3 & 5）**：待第 2 节的 4 项 TB378FC 一手事实核实完毕后，直接依据真实 `sns_reg_config`（或 `boards/zhiyu/board.toml` 中的显式板级声明）决定必需文件清单与是否包含 ODM 覆盖，而不是用"目录存在就打、不存在就静默跳过"的隐式分支。
- **不违反开源合规边界**：绝不向 Git 提交任何联想/高通原厂传感器配置或单机 `persist` 校准文件；`prebuilt.py` 同时禁止 `erhai-sensors.pack` 与 `zhiyu-sensors.pack` 进入可分发预构建归档。
- **并发与生命周期**：本提案仅涉及离线固件提取、主机/安装环境打包及启动期只读 FAT 加载检查，不改变内核并发、中断、DMA/SMMU 或电源生命周期状态机。

### 拆分计划（拆为独立可编译、可验证的小型线性 PR，每个 `<= 2` 个非测试模块）

待补齐第 2 节的 TB378FC 真实固件证据后，按依赖顺序拆为 2–3 个小 PR：

1. **PR 1 — 提取器与 `SSCPACK1` 打包/加载契约对齐**（模块：`drivers/soc`、`tools`）
   - `tools/extract-zuxos-fw.py`：移除重复 `build_sscpack1()` / `SOC0_QRD`，按核实后的真实 ZUXOS 路径提取传感器配置树至 `firmware/vendor/zhiyu/sensors/`（清理旧残留文件，并确认与 `pack_addon` 路径过滤/长度约束的隔离）。
   - `drivers/soc/sensors/make-erhai-sensor-pack.py`：按核实后的单一权威布局接收 TB378FC 传感器配置，保持常规文件/无符号链接/仓库外输出/4 MiB 上限校验。
   - `drivers/soc/sensors/Sm8750Sensors/SensorsLoad.c`（及 `SensorsLoad.h` 注释）：使 `SL_HAS_JSON_LIST` 与真实传感器列表路径及 `Sm8750Sensors.cpp` 日志一致。
   - 同步修正 `drivers/soc/sensors/Sm8750Sensors/tests/{run-host-tests.py,load.c}`（从 `boards/zhiyu/board.toml` 派生 `SL_PATH`）与 `tests/host-tests.toml` 路径触发器。

2. **PR 2 — 安装器单源配置与容错收口**（模块：`tools/installer`、`tools/build-support`）
   - `tools/installer/sensors.py`：改为从 `tools/board.py` 读取 `FIRMWARE` 与 `CONFIG['sensors']['esp_path']`，消除硬编码路径。
   - `tools/installer/main.py`：`sensor_pack()` 明确处理缺失本地固件目录的情况（或将其转为清晰的 `ValueError`），避免在未提取传感器配置时以未捕获 `FileNotFoundError` 中断安装/更新。
   - `tools/build-support/prebuilt.py`：将 `'zhiyu-sensors.pack'` 加入 `FORBIDDEN_MARKERS`，防止单机校准包混入预构建归档。
   - 同步修正 `tests/installer/{test_install.py,test_tablet.py}` 的 `erhai-sensors.pack` 硬编码与无提取固件时的隔离单测。

3. **PR 3（按需，视平板端离线安装需求定）— `installer.img` 本地传感器配置输入方案**（模块：`tools`、`firmware/vendor`）
   - 明确本地构建 `installer.img` 时是否显式引入外部/已提取的 `firmware/vendor/zhiyu/sensors/`（同时保证不破坏 `git ls-files` 的可复现性，也不把专有固件打入公开发布的 `installer.img`），并更新 `firmware/vendor/zhiyu/README.md`。

## 4. 验证矩阵与放行判据 / 4. Verification Matrix & Acceptance Criteria

1. **前置证据核验（PR 1 编码前必达）**：
   - 记录 TB378FC 真实 ZUXOS `/vendor/etc/sensors/sns_reg_config`（脱敏后的指令行结构，不含专有二进制）、文件列表（是否含 `json.lst`、是否含符号链接、是否存在 ODM 传感器配置）以及真机 `persist`/`soc0` 结构。
2. **宿主机单元测试（必须先在旧代码上复现失败，修复后通过）**：
   - 扩展 `drivers/soc/sensors/Sm8750Sensors/tests/run-host-tests.py` 与 `load.c`（C11 + `-Wall -Wextra -Werror` + ASan/UBSan + `mtools` FAT32 ESP 镜像）：验证 `SL_PATH`（`EFI/DARWIN/zhiyu-sensors.pack`）大小写不敏感读取、损坏包/超限包拒绝，以及 `sl_contents()` 精确返回 `SL_HAS_REG_CONFIG | SL_HAS_JSON_LIST | SL_HAS_REGISTRY | SL_HAS_SOC0`。
   - 新增/扩展 `make-erhai-sensor-pack.py` 与 `extract-zuxos-fw.py` 宿主机测试（并注册至 `tests/host-tests.toml` 与 `tests/zhiyu/run_zhiyu_tests.py`）：验证与真实 ZUXOS 结构一致的输入能够成功打包且不重复生成 `sm8750-sensors.pack`；验证缺少必需列表或包含符号链接时必败。
   - 更新 `tests/installer/test_install.py` 与 `test_tablet.py`：验证缺失 `firmware/vendor/zhiyu/sensors` 时不崩溃并输出清晰告警；验证 `prebuilt.py` 拦截 `zhiyu-sensors.pack`。
3. **真机端到端验收（由贡献者在个人设备上执行）**：
   - 使用真实 ZUXOS 镜像运行 `tools/extract-zuxos-fw.py`，随后通过 `tools/install update`（或生成并写入 `EFI/DARWIN/zhiyu-sensors.pack`）更新 `macos_esp`；
   - 重启进入 macOS 后通过 `COM4` 确认：
     - `Sm8750Sensors: pack: ok: ... from the ESP`
     - `Sm8750Sensors: sns: lookup answered type=accel found=1` 与 `ambient_light found=1`
   - 验证四方向自动旋转、触控坐标随旋转同步（`erhai-touch-rotation`）、四扬声器声道随旋转同步（`erhai-speaker-rotation`），以及磁吸键盘接入时锁定 `0°` 横屏、拔出后恢复自动旋转；同时确认睡眠/唤醒与基本功能无回退。
4. **本提案暂不覆盖的边界**：
   - `drivers/soc/sensors/Sm8750Sensors/tests/streams.c` 中硬编码一加 `rgb` 传感器通道布局（`SS_RGB_LUX`）的既有测试适配（独立议题）；
   - 自动亮度曲线（ALS）标定调优。

## 5. 影响范围与安全隔离边界 / 5. Affected Scope & Security/Containment Boundary

- **涉及模块 / Modules**：跨越 4 个非测试模块，因此按第 3 节拆分为多个独立 PR（每个 PR `<= 2` 个非测试模块）：
  - `drivers/soc`（`drivers/soc/sensors/make-erhai-sensor-pack.py`、`drivers/soc/sensors/Sm8750Sensors/SensorsLoad.{c,h}`）
  - `tools`（`tools/extract-zuxos-fw.py`、`tools/installer-build`）
  - `tools/installer`（`tools/installer/sensors.py`、`tools/installer/main.py`）
  - `tools/build-support`（`tools/build-support/prebuilt.py`）及文档 `firmware/vendor/zhiyu/README.md`
- **预计非测试代码规模 / Estimated non-test LOC**：合计约 80–120 行净变更（拆为 PR 1 约 40–50 行、PR 2 约 30–40 行、PR 3 约 20–30 行）。
- **安全、权限与存储隔离边界 / Security & storage boundary**：**无放宽 / Unchanged**。
  - `persist` 分区仍严格保持 `blockdev --setro` + `mount -o ro,noload` 只读读取；
  - `make-erhai-sensor-pack.py` 维持常规文件、禁止符号链接、禁止写入仓库检出目录与 4 MiB 包体积上限；
  - `Sm8750Sensors` 仅对 `macos_esp` 做只读 FAT 加载，FastRPC 文件服务仍为只读且拒绝写操作；
  - `tools/build-support/prebuilt.py` 增强拦截范围（新增 `zhiyu-sensors.pack`），收紧而非放宽隔离边界。

## 合规与来源确认 / Compliance & Provenance

- [x] 已确认提案不含 Apple 二进制/恢复镜像内容、设备序列号、MAC 地址、单机校准数据、凭据或个人路径 / Confirmed free of Apple binaries/images, serial numbers, wireless addresses, per-device calibration, credentials, or personal paths
