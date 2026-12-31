#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""End-to-end host verification suite for Lenovo Xiaoxin Pad Pro GT 13 (TB378FC / zhiyu).

Runs:
  1. Board contract & hardware isolation assertions (boards/zhiyu/board.toml, modules.toml, gop.toml)
  2. Open-source compliance audit (no proprietary firmware blobs committed under firmware/vendor/zhiyu/)
  3. All 12 board-header C/C++ code generators against boards/zhiyu/board.toml
  4. All 9 TB378FC C++17 ASan+UBSan (-Wall -Wextra -Werror) driver host unit tests
  5. Python syntax & tool integration checks (tools/board.py, project_identity.py, extract-zuxos-fw.py)
"""
from pathlib import Path
import os
import py_compile
import runpy
import subprocess
import sys
import tempfile
import tomllib

REPO = Path(__file__).resolve().parents[2]
BOARD_DIR = REPO / 'boards/zhiyu'
BOARD_TOML = BOARD_DIR / 'board.toml'


def run(cmd, **kwargs):
    print('  $', ' '.join(map(str, cmd)))
    env = dict(os.environ)
    env['PATH'] = '/usr/sbin:/sbin:' + env.get('PATH', '')
    subprocess.run(cmd, cwd=REPO, env=env, check=True, **kwargs)


def check_board_contract():
    print('[1/5] Checking TB378FC board contract & hardware isolation...')
    board_mod = runpy.run_path(str(REPO / 'tools/board.py'))
    assert board_mod['DEFAULT'] == BOARD_DIR, f"Expected default board {BOARD_DIR}, got {board_mod['DEFAULT']}"
    cfg = tomllib.loads(BOARD_TOML.read_text())
    mod = tomllib.loads((BOARD_DIR / 'modules.toml').read_text())
    gop = tomllib.loads((BOARD_DIR / 'gop.toml').read_text())

    # Strict hardware isolation: zero OnePlus-only modules or sections
    forbidden_modules = {'ErhaiPump', 'ErhaiPenCharger', 'ErhaiKeyboard'}
    leaked = forbidden_modules.intersection(mod['modules'])
    assert not leaked, f'Forbidden OnePlus-only modules linked: {leaked}'
    assert 'pump' not in cfg['power'], 'OnePlus SC8547A charge pump must not be present on TB378FC'
    assert 'stylus' not in cfg, 'OnePlus CPS8601 stylus charger must not be present on TB378FC'

    # Panel & GOP consistency
    assert cfg['display']['panel']['active'] == [3504, 2190]
    assert cfg['display']['panel']['size_mm'] == [280, 175]
    assert [m['hz'] for m in cfg['display']['panel']['modes']] == [120, 144, 90, 60]
    assert cfg['display']['panel']['dsc']['bpc'] == 10
    assert cfg['display']['panel']['dsc']['first_line_bpg_offset'] == 13
    assert cfg['display']['panel']['dsc']['rc_range_0_max_qp'] == 8
    assert cfg['display']['panel']['off_commands_hs'] is True
    assert gop['arm-io']['gop-display']['u32']['framebuffer-width'] == 3504
    assert gop['arm-io']['gop-display']['u32']['framebuffer-height'] == 2190
    assert gop['arm-io']['gop-display']['u32']['framebuffer-stride'] == 3504 * 4

    # Backlight, Touch, Pogo Keyboard, Audio, Camera, SDHC, Power, Wi-Fi, Buttons, Torch
    assert cfg['display']['backlight']['controller'] == 'aw99706'
    assert cfg['display']['backlight']['i2c_pins'] == [[8, 9], [0, 1]]
    assert cfg['keyboard']['vid'] == 0x17ef and cfg['keyboard']['pid'] == 0x62b2
    assert cfg['keyboard']['uart'] == 0x00a88000 and cfg['keyboard']['direction_pin'] == 29
    assert cfg['audio']['amp'] == 'aw88480' and cfg['audio']['link_slots'] == 4
    cam_sensors = {s['position']: s for s in cfg['camera']['sensor']}
    assert cam_sensors['rear']['chip'] == 'OV13B10' and cam_sensors['front']['chip'] == 'GC08A8'
    assert cam_sensors['rear']['lens']['driver'] == 'DW9807' and len(cfg['camera']['rails']) == 9
    assert 'Sm8750Gunyah' in mod['modules']
    assert cfg['sdhc']['vmmc_resource'] == 'ldob9' and cfg['sdhc']['cd_gpio'] == 55
    assert cfg['power']['battery_layout'] == 'lenovo-zhiyu'
    assert cfg['power']['stock_charge_limit_ua'] == 9400000
    assert cfg['wifi']['default_power_save'] == 0
    assert cfg['input']['pon_vol_down_bit'] == 0x40 and cfg['input']['gpio_vol_up_bit'] == 0x01
    assert cfg['adt']['chosen']['erhai-torch']['u64']['channel-mask'] == 0x09
    assert 'hall_gpio' not in cfg['sleep'] and 'kbd_gpio' not in cfg['sleep']

    # Verify tools/build boot_arguments() emits power-key + USB-C wake only (no invalid GPIO 31 wake)
    build_mod = runpy.run_path(str(REPO / 'tools/build'))
    with tempfile.TemporaryDirectory(prefix='zhiyu-bootargs-') as tmp_dir:
        boot_args = build_mod['boot_arguments'](Path(tmp_dir), True, reset_after=0).split()
    assert 'sm8750-sleep-wake=0x5' in boot_args, f'Unexpected sleep wake mask in {boot_args}'
    assert 'sm8750-policy-lid=0' in boot_args, f'Unexpected policy-lid in {boot_args}'
    assert not any(a.startswith(('sm8750-sleep-hall-gpio=', 'sm8750-sleep-kbd-gpio=')) for a in boot_args), boot_args

    # Protected LUN0 GPT (exact 17 Lenovo partitions ending at LBA 6365607)
    prot = cfg['installer']['protected']
    assert len(prot) == 17, f'Expected 17 protected Lenovo LUN0 partitions, got {len(prot)}'
    assert prot[0]['name'] == 'proinfo' and prot[0]['first'] == 6
    assert prot[-1]['name'] == 'dataext_b' and prot[-1]['last'] == 6365607

    # Open-source compliance: zero binary blobs tracked in git under firmware/vendor/zhiyu/
    if (REPO / '.git').exists():
        tracked = subprocess.check_output(
            ['git', '-C', str(REPO), 'ls-files', 'firmware/vendor/zhiyu'], text=True
        ).splitlines()
        assert tracked == ['firmware/vendor/zhiyu/README.md'], f'Tracked blobs in firmware/vendor/zhiyu/: {tracked}'
    else:
        fw_entries = [p.name for p in (REPO / 'firmware/vendor/zhiyu').iterdir()]
        assert fw_entries == ['README.md'], f'Unexpected files in firmware/vendor/zhiyu/: {fw_entries}'
    print('  PASS: board contract & open-source compliance verified.')


def check_generators(out: Path):
    print('[2/5] Running all 12 board-header code generators...')
    generators = [
        (['drivers/soc/display/dpu/board-header.py', BOARD_TOML, out / 'ErhaiDpuBoard.h'], 'kPanelOffHs = true'),
        (['drivers/board/zhiyu/backlight/generate.py', BOARD_TOML, out / 'ZhiyuBacklightBoard.h'], 'kHwenGpio = 88u'),
        (['drivers/common/touch/board-header.py', BOARD_TOML, out / 'TouchBoard.h'], 'panel_width = 3504'),
        (['drivers/board/zhiyu/keyboard/board-header.py', BOARD_TOML, out / 'KeyboardBoard.h'], 'vid = 0x17efu'),
        (['drivers/soc/audio/board-header.py', BOARD_TOML, out / 'ErhaiAudioBoard.h'], 'ERHAI_AUDIO_LINK_SLOTS 0x4U'),
        (['drivers/soc/audio-input/board-header.py', BOARD_TOML, out / 'ErhaiMicBoard.h'], 'micbias_mv = 0x708'),
        (['drivers/soc/camera/board-header.py', BOARD_TOML, out / 'ErhaiCameraBoard.h'], '&erhaicamera::OV13B10'),
        (['drivers/soc/power/compile.py', '--header', BOARD_TOML, out / 'ErhaiPowerBoard.h'], 'ZHIYU_STOCK_CHARGE_LIMIT_UA 9400000u'),
        (['drivers/soc/wifi/board-header.py', BOARD_TOML, out / 'ErhaiWifiBoard.h'], 'ERHAI_WIFI_DEFAULT_PS 0'),
        (['drivers/soc/sensors/board-header.py', BOARD_TOML, out / 'ErhaiSensorsBoard.h'], 'zhiyu-sensors.pack'),
        (['drivers/soc/thermal/board-header.py', BOARD_TOML, out / 'ErhaiThermalConnectors.h'], 'pmih0108_usb1_conn_therm'),
        (['drivers/soc/usb/host/board-header.py', BOARD_TOML, out / 'ErhaiUsbHostBoard.h'], 'orientationGpio = 61'),
    ]
    for args, needle in generators:
        run([sys.executable, *args])
        header_path = args[-1]
        text = Path(header_path).read_text()
        assert needle in text, f'{header_path} missing expected token {needle!r}'
    print(f'  PASS: all {len(generators)} board headers generated cleanly.')


def check_cpp_tests(out: Path):
    cxx = ['c++', '-std=c++20', '-Wall', '-Wextra', '-Werror',
           '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
    cc = ['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
          '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
    tests = [
        (cxx, 'test_aw99706', ['drivers/board/zhiyu/backlight/tests/test_aw99706.cpp'], []),
        (cxx, 'test_nt36526e', ['drivers/board/zhiyu/touch/tests/test_nt36526e.cpp'], []),
        (cxx, 'test_virtual_kbd', ['drivers/board/zhiyu/touch/tests/test_virtual_kbd.cpp'], []),
        (cxx, 'test_lenovo_pogo', ['drivers/board/zhiyu/keyboard/tests/test_lenovo_pogo.cpp'], []),
        (cxx, 'test_pogo_session', ['drivers/board/zhiyu/keyboard/tests/test_pogo_session.cpp'], [f'-I{out}']),
        (cxx, 'test_keyboard_clock_and_tp', ['drivers/board/zhiyu/keyboard/tests/test_keyboard_clock_and_tp.cpp'], [f'-I{out}']),
        (cxx, 'zhiyu_camera_host', ['drivers/soc/camera/tests/zhiyu_camera_host.cpp'],
         [f'-I{out}', '-Idrivers/soc/camera', '-Idrivers/common/rpmh', '-Idrivers/common/include']),
        (cxx, 'virt_abi_host', ['drivers/soc/virt/tests/abi_host.cpp'],
         ['-Idrivers/soc/virt', '-Idrivers/common/include']),
        (cxx, 'torch_host', ['drivers/soc/torch/tests/torch_host.cpp'],
         ['-Idrivers/soc/torch', '-Idrivers/common/include']),
        (cxx, 'zhiyu_sdhc_host', ['drivers/common/ramblock/tests/zhiyu_sdhc_host.cpp'], []),
        (cxx, 'zhiyu_charge_limit', ['drivers/soc/power/tests/zhiyu_charge_limit.cpp'], []),
        (cc, 'power_battmgr_host', ['drivers/soc/power/protocol/BatteryBattmgr.c',
                                    'drivers/soc/power/protocol/Test/battmgr.c'],
         ['-Idrivers/soc/power/protocol']),
        (cc, 'power_wire_host', ['drivers/soc/power/protocol/BatteryBattmgr.c',
                                 'drivers/soc/power/tests/wire.c'],
         ['-Idrivers/soc/power/protocol']),
        (cxx, 'power_reserve_host', ['drivers/soc/power/tests/reserve.cpp'], ['-Idrivers/soc/power']),
        (cxx, 'power_telemetry_host', ['drivers/soc/power/tests/telemetry.cpp'],
         [f'-I{out}', '-Idrivers/soc/power', '-Idrivers/soc/power/protocol', '-Idrivers/soc/power/Sm8750Power']),
        (cxx, 'power_source_host', ['drivers/soc/power/tests/power-source/power_source.cpp'],
         [f'-I{out}', '-Idrivers/soc/power', '-Idrivers/soc/power/protocol', '-Idrivers/soc/power/Sm8750Power',
          '-Idrivers/soc/power/tests/power-source']),
        (cxx, 'test_persist_mac', ['drivers/soc/ufs/tests/test_persist_mac.cpp'], []),
        (cxx, 'speaker_route', ['drivers/soc/audio/tests/speaker_route.cpp'], [f'-I{out}', '-Idrivers/soc/audio', '-Idrivers/common/include']),
        (cc, 'zhiyu_mfc_host', ['drivers/soc/audio/tests/zhiyu_mfc_host.c',
                                'drivers/soc/audio/Sm8750Audio/Sm8750AudioReach.c',
                                'drivers/soc/audio/Sm8750Audio/Sm8750Gpr.c'],
         [f'-I{out}', '-Idrivers/soc/audio/Sm8750Audio']),
        (cxx, 'thermal_channels', ['drivers/soc/thermal/tests/channels.cpp'], [f'-I{out}', '-Idrivers/soc/thermal', '-Idrivers/common/include']),
    ]
    print(f'[3/5] Compiling and executing {len(tests)} C/C++17 ASan+UBSan host unit tests...')
    for compiler, name, srcs, flags in tests:
        exe = out / name
        run([*compiler, *flags, *srcs, '-o', str(exe)])
        run([str(exe)])

    # SensorsLoad.c + FatVolume.c FAT32 ESP pack loader verification (C11 ASan+UBSan)
    sensor_tests = runpy.run_path(str(REPO / 'drivers/soc/sensors/Sm8750Sensors/tests/run-host-tests.py'))
    esp_img = sensor_tests['esp_image'](out, sensor_tests['sample_pack']())
    load_exe = out / 'sensors_load_host'
    run([*cc, f'-I{out}', '-Idrivers/common/fat',
         'drivers/soc/sensors/Sm8750Sensors/tests/load.c',
         'drivers/soc/sensors/Sm8750Sensors/SensorsLoad.c',
         'drivers/soc/sensors/Sm8750Sensors/SensorsPack.c',
         'drivers/common/fat/FatVolume.c', '-o', str(load_exe)])
    run([str(load_exe), str(esp_img)])
    print(f'  PASS: all {len(tests) + 1} C/C++17 ASan+UBSan unit tests passed.')


def check_python_and_tools():
    print('[4/5] Running Python syntax & build-tool integration checks...')
    py_files = [
        'tools/board.py',
        'tools/extract-zuxos-fw.py',
        'tools/project_identity.py',
        'tools/boot-stage-darwin.py',
        'tools/installer/sensors.py',
        'tools/build-support/desktop.py',
        'drivers/board/zhiyu/backlight/generate.py',
        'drivers/board/zhiyu/backlight/compile.py',
        'drivers/board/zhiyu/touch/compile.py',
        'drivers/board/zhiyu/keyboard/board-header.py',
        'drivers/board/zhiyu/keyboard/compile.py',
        'drivers/soc/audio/compile.py',
        'drivers/soc/camera/board-header.py',
        'drivers/soc/display/dpu/board-header.py',
        'drivers/soc/power/compile.py',
        'drivers/soc/wifi/board-header.py',
    ]
    for rel in py_files:
        py_compile.compile(str(REPO / rel), doraise=True)

    ident = runpy.run_path(str(REPO / 'tools/project_identity.py'))['firmware']()
    assert ident['system-firmware-version'].startswith('XiaoxinPad-Pro-GT13-macOS '), ident
    run([sys.executable, 'tools/build', '--help'], stdout=subprocess.DEVNULL)
    run([sys.executable, 'tools/extract-zuxos-fw.py', '--help'], stdout=subprocess.DEVNULL)
    run([sys.executable, '-m', 'unittest', 'drivers/soc/sensors/tests/test_sensor_pack.py'])
    run([sys.executable, '-m', 'unittest', 'tests/installer/test_sensors.py'])
    print('  PASS: Python syntax & tool integration verified.')


def check_upstream_display_limits(out: Path):
    print('[5/5] Running upstream display limits verification...')
    run([sys.executable, 'drivers/soc/display/tests/board-limits.py', out / 'ErhaiDpuBoard.h'])
    print('  PASS: upstream display limits verified for 3504x2190 panel.')


def main():
    with tempfile.TemporaryDirectory(prefix='zhiyu-tests-') as tmp:
        out = Path(tmp)
        check_board_contract()
        check_generators(out)
        check_cpp_tests(out)
        check_python_and_tools()
        check_upstream_display_limits(out)
    print('\nALL TB378FC (zhiyu) HOST VERIFICATION CHECKS PASSED!')


if __name__ == '__main__':
    main()
