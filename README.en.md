<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Lenovo Xiaoxin Pad Pro GT 13 (TB378FC / `zhiyu`) Native macOS 27.3.1 Port

[简体中文](README.md) · [Porting & Hardware Reference](docs/TB378FC-PORT.md) · [Sensor Pack Design](docs/ZHIYU-SENSOR-PACK-DESIGN.md)

Standalone open-source native **macOS 27.3.1 (`26C91` / `mac17j`)** port for the **Lenovo Xiaoxin Pad Pro GT 13 (`TB378FC` / `zhiyu` / Qualcomm Snapdragon 8 Elite `SM8750P` / Adreno 830v1)** (currently synced to upstream **`v1.2.0`**).

Built on the [`onepluspad-2pro-macos` v1.2.0](https://github.com/yzddmr6/onepluspad-2pro-macos) multi-board architecture (Stage 0 → Board UEFI → UniXNU touch boot menu → DarwinLoader → XNU + TurnipMetal 1.2.0 + `Sm8750Gunyah`) and integrating verified TB378FC board drivers and hardware truth from `zhiyu-macos`, `tb378fc-ubuntu`, `legion-y700-gen4-macos`, and `xiaoxin-gt13-tb378fc-macos`.

> **Open-Source Compliance**: This repository contains **zero** proprietary Apple binaries or Lenovo/Qualcomm vendor firmware blobs (and zero per-device `IDENTITY.BIN`, `zhiyu-sensors.pack`, or `persist` data). Extract your own device firmware locally with `tools/extract-zuxos-fw.py` into `firmware/vendor/zhiyu/`.

## Live Hardware Verification Status (TB378FC 12 GB + 512 GB, Slot A Dual-Boot)

Verified on real hardware booting standalone on **Slot A** (`boot_a` hooked with Stage 0 over stock ZUXOS 2.5 Android 17 + `macos_esp` + `macos_nvram` + 255.23 GiB persistent APFS `macos`), now synced with upstream **`v1.2.0`** (host-tested and full kernel/UEFI/utilities build-verified):

- **Upstream `v1.2.0` Sync Highlights (Build & Host-Test Verified, Pending On-Device Retest)**:
  - **Hardware Virtualization (Docker & Linux VMs)**: Added `Sm8750Gunyah` (using live FDT `gunyah-resource-manager` handoff in `DarwinLoader`) + built-in `krunkit` to run Docker and Linux VMs natively on Snapdragon virtualization hardware (see [userland/virt/README.md](userland/virt/README.md)).
  - **Graphics & External HiDPI Displays**: Upgraded to **TurnipMetal 1.2.0**, added 2K/4K external HiDPI scaled desktop modes (up to 3200×1800), and doubled compressed memory ceiling for large apps (~14 GB).
  - **Sleep, OSK & Non-Blocking Boot Menu**: Sleep/wake reliability fixes, sandboxed app & key-remapper OSK fixes, and non-blocking `nt36536_start_step()` in `drivers/board/zhiyu/touch/Nt36536Protocol.h` so boot-menu buttons respond immediately while touch firmware downloads.
- **Lenovo PD/PPS Telemetry & Battery SOH Fixes (Verified on Hardware)**:
  - `ErhaiPower` reads Lenovo HQ battmgr properties (`0x60/47` total input current `IBUS`, `0x60/36` battery health `SOH`) and real Qualcomm QBG gauge registers (`PbmDesign` / `PbmFull` / `PbmChargeCounter`), fixing 0.01 A PD input current reporting and mismatched SOC/SOH.

- **Unified Slot A Dual-Boot & One-Click OS Switching (Verified)**:
  - `boot-hook.py` wraps stock ZUXOS 2.5 `boot_a` with Stage 0 + UEFI while preserving the stock Android 17 kernel and AVB properties.
  - `[boot.stage0] sdam_offset = 0x64` works around Lenovo TB378FC XBL/ABL clearing PMIC SDAM2 `0x50..0x51` across `EfiResetCold`, enabling reliable one-click **Android ↔ macOS** switching from the UniXNU touch menu.
  - Booting stock Android once on Slot A sets `slot-successful:a = yes`, permanently removing the 7-boot A/B retry limit.
- **Core Kernel, Storage & GPU (Verified)**:
  - XNU `26C91` (`v1.1.0`, 191 patches: sequential 8-core bringup, PAC single-process recovery, EndpointSecurity / XProtect / OCR, PMIC reset cause) + **TurnipMetal 1.1.0** (Adreno 830v1).
  - `NativeUfs` with **WriteBooster** (`3 of 3 flags set`) and 4 interrupt delivery threads; `NativeRamBlock` persistent APFS Data volume.
- **Display, Backlight, Touch, Pogo Keyboard & Buttons (Verified)**:
  - CSOT NT36526 `3504×2190` dual-DSI DSC 1.2 (60/90/120/144 Hz), linear-light True Tone / Night Shift UCSC, dual AW99706B `ZhiyuBacklight`.
  - `ZhiyuTouch` (NT36526E touch + AP501U stylus + display wake) and unified lock/desktop OSK.
  - `ZhiyuKeyboard` + `ErhaiCoverHID` (QUP1 SE2 magnetic pogo keyboard + native MT2 clickpad + wake).
  - `ErhaiButtons` adapted for TB378FC's inverted volume wiring (PON RESIN = Vol-, GPIO6 = Vol+), 4-angle volume rotation (`90°/180°` swap), and Power + Vol- screenshot chord.
- **Sensors, Auto-Brightness & Auto-Rotation (Verified)**:
  - Per-device ESP sensor pack (`EFI/DARWIN/zhiyu-sensors.pack`, 374 files, `/vendor/etc/sensors/config/json.lst` + device `persist` registry) brings up `sensortek stk_stk6b9x` ALS auto-brightness and accel/gyro 4-way auto-rotation.
- **Wi-Fi 7, Bluetooth & Quad Audio (Verified)**:
  - `Sm8750Wifi` fixes Lenovo WCN7860 firmware `WLAN.GNG.1.0-03969.5` via `WMI_RSRC_CFG_FLAGS2_RX_PEER_METADATA_VERSION = V1A`, eliminating TX crash `ExIPC cause=600a`.
  - `Sm8750Bluetooth` (`brhbtfw20.mbn` + H4 zero timeouts) and `ErhaiAudio` (4×4 Q14 MFC mix + quad `AW88480` speakers).
- **Dual Cameras, VCM Autofocus, ISP & Rear Flash LED (Verified)**:
  - `Sm8750Camera` drives rear `OV13B10` (13 MP, CCI0 Master 0 `0x36`, `MCLK3 = 19.2 MHz`, TLMM GPIO 11 reset, CSIPHY5 `560 MHz`, `2104×1560` RAW10 30 fps `GRBG`) + `DW9807` VCM (`0x0c`, separate 2-byte MSB/LSB writes) and front `GC08A8` (8 MP, software I2C GPIO 117/118 `0x31`, `MCLK4 = 19.2 MHz`, CSIPHY1 `336 MHz`, `3264×2448` RAW10 24 MiB SMMU ping-pong `RGGB`) over pure SPMI PMIC rails with ON-only shared CSIPHY rails.
  - `ErhaiCameraIsp` sets upright landscape orientation (`rear_isp_rotate180 = 0`, `front_isp_rotate180 = 0`), disables OnePlus lens shading (`use_erhai_shading = 0`), and adds highlight-clip desaturation roll-off to keep bright white lights neutral white; live preview and front/rear switching verified on hardware.
  - `Sm8750Torch` honors `/chosen/erhai-torch` board `channel-mask = 0x09` (PM8550 channels `<1 4>`, APID 617) and `max-milliamps = 200`, verified live via menu-bar 4-level dimming (`60 / 100 / 160 / 200 mA`) and `erhai-torch`.
- **Pending / Remaining Work**:
  - Wiring `ZhiyuSdhc.h` (microSD) and `PersistMac.h` into kernel boot/storage paths;
  - Bundling local sensor config in `installer.img` (PR 3 of [docs/ZHIYU-SENSOR-PACK-DESIGN.md](docs/ZHIYU-SENSOR-PACK-DESIGN.md));
  - Live re-verification of external 4K/5K USB-C DP output.

## Verification

Run the full host verification suite (board contract audit, open-source compliance check, all 12 header generators, all 14 C/C++17 ASan+UBSan unit tests including ESP FAT32 sensor pack loading, Python sensor/installer tests, and display limits):

```bash
python3 tests/zhiyu/run_zhiyu_tests.py
```

## Firmware & Sensor Pack Extraction

```bash
python3 tools/extract-zuxos-fw.py \
  --images-dir /path/to/TB378_ZUXOS_Tool/image \
  --out firmware/vendor/zhiyu

python3 drivers/soc/sensors/make-erhai-sensor-pack.py \
  --config-dir firmware/vendor/zhiyu/sensors \
  --persist-dir /path/to/extracted_persist/sensors/registry/registry \
  --out /path/to/deploy/zhiyu-sensors.pack
```

> **Safety Notes**:
> - Never modify LUN0 protected entries `1..17` (`proinfo..dataext_b`, `LBA 6..6365607`).
> - Always back up stock `boot_a.bin`, `persist.bin`, and GPT headers before flashing.
> - After flashing `boot_a`, select **Android** once from the UniXNU menu so stock Android marks `slot-successful:a = yes` and clears the 7-boot retry countdown.

See [docs/TB378FC-PORT.md](docs/TB378FC-PORT.md) for the complete hardware map, GPT protection rules, and architecture notes.
