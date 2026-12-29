<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Lenovo Xiaoxin Pad Pro GT 13 (TB378FC / `zhiyu`) Native macOS 27.3.1 Port

[简体中文](README.md) · [Porting & Hardware Reference](docs/TB378FC-PORT.md)

Standalone open-source native **macOS 27.3.1 (`26C91` / `mac17j`)** port for the **Lenovo Xiaoxin Pad Pro GT 13 (`TB378FC` / `zhiyu` / Qualcomm Snapdragon 8 Elite `SM8750P` / Adreno 830v1)**.

Built on the [`onepluspad-2pro-macos` v1.0.1](https://github.com/yzddmr6/onepluspad-2pro-macos) multi-board architecture (Stage 0 → Board UEFI → UniXNU touch boot menu → DarwinLoader → XNU + TurnipMetal) and integrating verified TB378FC board drivers and hardware truth from `zhiyu-macos`, `tb378fc-ubuntu`, `legion-y700-gen4-macos`, and `xiaoxin-gt13-tb378fc-macos`.

> **Open-Source Compliance**: This repository contains **zero** proprietary Apple binaries or Lenovo/Qualcomm vendor firmware blobs. Extract your own device firmware locally with `tools/extract-zuxos-fw.py` into `firmware/vendor/zhiyu/`.

## Highlights

- **Display**: 13.0" CSOT NT36526 `3504×2190` (`280×175 mm`), dual-DSI DSC 1.2 (10 bpc / 8 bpp, slice `876×30`, `first_line_bpg_offset=13`, `rc_range_0_max_qp=8`), 60/90/120/144 Hz seamless DFPS, HS-mode panel off, 5 Retina HiDPI scales.
- **Backlight**: Dual Awinic AW99706B (`ZhiyuBacklight`) with automatic master→slave `CFG2 (ILED_MAX)` sync and 1% minimum floor (`41..4095`).
- **Touch, Stylus & Zero-TCC OSK**: Novatek NT36526E-THP SPI (`ZhiyuTouch`) with self-describing firmware header parsing, 10-finger touch, AP501U 4095-level active pen, and built-in `VirtualKbdHID` (`0x1af4:0x4b42/4b43`).
- **Magnetic Pogo Keyboard & Clickpad**: Native Lenovo TB378FC pogo cover (`ZhiyuKeyboard`, `0x17ef:0x62b2`, UART2 `0xa88000` @ 921600 8N1, half-duplex `tx-en` GPIO 29, PPP wire-escaped checksum + 64B rotating XOR, Mac Command/Option layout, 4-finger multitouch clickpad, Caps/FnLock LED sync).
- **Audio**: Quad Awinic AW88480 speakers (`ZhiyuAw88480.cpp`, rotation-aware 4-channel routing) + WCD939x dual analog microphones.
- **Cameras & Autofocus**: Front `GC08A8` (8MP, CSIPHY1) + Rear `OV13B10` (13MP, CSIPHY5) + `DW9807` VCM autofocus (`0x0c`, separate 2-byte MSB/LSB I2C writes, silent ramp-down), pure SPMI PMIC power with ON-only shared CSIPHY rails.
- **microSD (`sdhc_2`)**: BayHub BH201 support (`ZhiyuSdhc.h`), strictly controlling `ldob9` only (never touching rear camera `ldob8`), GPIO 55 card detect, external feedback clock (`0x260` bit 24), 4 mA drive strength, 256 KiB blocks.
- **Power & Battery Protection**: Standard `qcom_battmgr` (`lenovo-zhiyu`, 9.4 A stock ceiling, NO OnePlus SC8547A/CPS8601), 80% / 40–60% / pure bypass modes with thermal, low-battery, and shutdown-restore guards.
- **Connectivity & External Display**: WCN7860 Wi-Fi 7 (`ps=0` default) + AirDrop + BT 5.4 + LUN0 `persist` factory MAC reader (`PersistMac.h`) + USB-C 3.0 Host + 4K/5K DisplayPort + DP0 Audio + PM8550 Torch.

## Verification

Run the full host verification suite (board contract audit, open-source compliance check, all 12 header generators, and all 9 C++17 ASan+UBSan driver unit tests):

```bash
python3 tests/zhiyu/run_zhiyu_tests.py
```

## Firmware Extraction

```bash
python3 tools/extract-zuxos-fw.py \
  --images-dir /path/to/TB378_ZUXOS_2.0.10.252_Tool/image \
  --out firmware/vendor/zhiyu
```

See [docs/TB378FC-PORT.md](docs/TB378FC-PORT.md) for the complete hardware map, GPT protection rules, and architecture notes.
