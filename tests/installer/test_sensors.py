#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Isolated host unit tests for tools/installer/sensors.py and Installer.sensor_pack()."""
import contextlib
import hashlib
import io
from pathlib import Path
import sys
import tarfile
import tempfile
import types
import unittest
from unittest.mock import patch

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools/installer'))
import main  # noqa: E402
import sensors  # noqa: E402


def _make_persist_tar(dest: Path) -> str:
    with tarfile.open(dest, 'w') as tar:
        for rel, body in (
            ('sensors/registry/registry/pakala_lsm6dsv_0.json.accel', b'{"accel":1}\n'),
            ('sensors/registry/sns_reg_version', b'1.0\n'),
        ):
            info = tarfile.TarInfo(rel)
            info.size = len(body)
            tar.addfile(info, io.BytesIO(body))
    return hashlib.sha256(dest.read_bytes()).hexdigest()


SOC_REPORT = (
    'SOC0 soc_id 639\n'
    'SOC0 revision 2.0\n'
    'SOCINFO hardware_platform 11\n'
    'SOCINFO hardware_platform_subtype 0\n'
    'SOCINFO platform_version 131072\n'
)


class _FakeChannel:
    def __init__(self, tar_path: Path, sha: str):
        self.tar_path = tar_path
        self.sha = sha

    def run(self, command, timeout=None):
        if command == 'installer-device sensors':
            return SOC_REPORT
        if command == 'sha256sum /run/sensors/persist.tar':
            return f'{self.sha}  /run/sensors/persist.tar'
        raise AssertionError(f'Unexpected command: {command}')

    def download(self, remote, local):
        assert remote == '/run/sensors/persist.tar'
        Path(local).write_bytes(self.tar_path.read_bytes())


class InstallerSensorTests(unittest.TestCase):
    def test_paths_derived_from_board_config(self):
        self.assertEqual(sensors.ROM, REPO / 'firmware/vendor/zhiyu/sensors')
        self.assertEqual(sensors.PACK, 'EFI/DARWIN/zhiyu-sensors.pack')

    def test_soc0_qrd_subtype_zero_is_qrd(self):
        attrs = sensors.soc0(SOC_REPORT)
        self.assertEqual(attrs['hw_platform'], b'QRD\n')
        self.assertEqual(attrs['platform_subtype'], b'QRD\n')
        self.assertEqual(attrs['soc_id'], b'639\n')

    def test_build_succeeds_with_tb378fc_rom_tree(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            rom = tmp / 'rom'
            (rom / 'config').mkdir(parents=True)
            (rom / 'sns_reg_config').write_bytes(b'version=1\nfile=input=json.lst\n')
            (rom / 'config/json.lst').write_bytes(b'a.json\n')
            (rom / 'config/a.json').write_bytes(b'{}\n')
            stage = tmp / 'stage'
            stage.mkdir()
            _make_persist_tar(stage / 'persist.tar')
            with patch.object(sensors, 'ROM', rom):
                out = sensors.build(SOC_REPORT, stage)
            self.assertTrue(out.is_file())
            self.assertEqual(out.read_bytes()[:8], b'SSCPACK1')

    def test_build_raises_value_error_when_rom_missing(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            stage = tmp / 'stage'
            stage.mkdir()
            _make_persist_tar(stage / 'persist.tar')
            with patch.object(sensors, 'ROM', tmp / 'missing-rom'):
                with self.assertRaisesRegex(ValueError, 'Missing extracted sensor configuration directory'):
                    sensors.build(SOC_REPORT, stage)

    def test_installer_sensor_pack_warns_cleanly_on_missing_rom_or_oserror(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            tar_path = tmp / 'persist.tar'
            sha = _make_persist_tar(tar_path)
            inst = object.__new__(main.Installer)
            inst.work = tmp / 'work'
            inst.bundle = tmp / 'bundle'
            inst.args = types.SimpleNamespace(serial='TESTSERIAL')
            inst.channel = _FakeChannel(tar_path, sha)

            # Case 1: missing ROM directory raises ValueError inside sensors.build() -> caught with warning.
            buf = io.StringIO()
            with patch.object(sensors, 'ROM', tmp / 'no-such-rom'), contextlib.redirect_stdout(buf):
                result = inst.sensor_pack()
            self.assertIsNone(result)
            self.assertFalse((inst.work / 'sensors').exists())
            self.assertIn('WARNING No sensor pack was built: Missing extracted sensor configuration directory', buf.getvalue())

            # Case 2: unexpected OSError (e.g. FileNotFoundError) also degrades cleanly with warning.
            buf = io.StringIO()
            with patch.object(sensors, 'build', side_effect=FileNotFoundError('disk vanished')), contextlib.redirect_stdout(buf):
                result = inst.sensor_pack()
            self.assertIsNone(result)
            self.assertIn('WARNING No sensor pack was built: disk vanished', buf.getvalue())


if __name__ == '__main__':
    unittest.main()
