#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Generate camera board constants from the supplied board.toml."""
import json
from pathlib import Path
import sys
import tomllib

def generate(source, target):
    c = tomllib.loads(Path(source).read_text())['camera']
    names = ['rear_address', 'rear_sda', 'rear_scl', 'rear_mclk', 'rear_mclk_gpio', 'rear_reset_ppid',
             'rear_phy', 'rear_link_hz', 'rear_lens_address', 'rear_eeprom_address',
             'front_address', 'front_sda', 'front_scl', 'front_mclk', 'front_mclk_gpio',
             'front_reset_gpio', 'front_phy', 'front_link_hz', 'mclk_hz', 'lanes']
    lines = ['// SPDX-License-Identifier: BSD-2-Clause-Patent', '// Generated from board.toml; do not edit.', '#pragma once']
    for name in names:
        lines.append(f'#define ERHAI_CAMERA_{name.upper()} {int(c[name])}u')
    lines.append(f'#define ERHAI_CAMERA_REAR_RESET_GPIO {int(c.get("rear_reset_gpio", 0))}u')
    lines.append(f'#define ERHAI_CAMERA_REAR_ROTATION_DEG {int(c.get("rear_rotation_deg", 0))}u')
    lines.append(f'#define ERHAI_CAMERA_FRONT_ROTATION_DEG {int(c.get("front_rotation_deg", 0))}u')
    lines.append(f'#define ERHAI_CAMERA_REAR_SENSOR {json.dumps(c.get("rear_sensor", "SC1300CS"))}')
    lines.append(f'#define ERHAI_CAMERA_FRONT_SENSOR {json.dumps(c.get("front_sensor", "SC820CS"))}')
    lines.append(f'#define ERHAI_CAMERA_REAR_LENS_DRIVER {json.dumps(c.get("rear_lens_driver", "CN3927"))}')
    if len(c['rails']) != 10:
        raise ValueError('Expected six sensor rail records, the focus motor and three shared PHY rails')
    for i, (name, sid, ldo, mv) in enumerate(c['rails']):
        lines.append(f'#define ERHAI_CAMERA_RAIL_{i} {{{json.dumps(name)}, {json.dumps(name)}, {json.dumps(name)}, {int(sid)}, {int(ldo)}, {int(mv)}, true}}')
    Path(target).parent.mkdir(parents=True, exist_ok=True)
    Path(target).write_text('\n'.join(lines) + '\n')

if __name__ == '__main__':
    generate(*sys.argv[1:])
