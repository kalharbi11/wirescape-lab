#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Owner-run, per-user installation; never sudo and never opens a device.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
python3 - "$root" "${1:-}" <<'PY'
from pathlib import Path
import os
import re
import shlex
import subprocess
import sys

root = Path(sys.argv[1])
if sys.argv[2] not in ('', '--default'):
    raise SystemExit('Usage: install-desktop-entry.sh [--default]')
make_default = sys.argv[2] == '--default'
try:
    sha7 = subprocess.run(['git', '-C', str(root), 'rev-parse', '--short=7', 'HEAD'],
                          text=True, capture_output=True, timeout=10, check=True).stdout.strip()
except (OSError, subprocess.SubprocessError):
    sha7 = ''
if not re.fullmatch(r'[0-9a-f]{7,40}', sha7):
    raise SystemExit('Cannot read this checkout\'s commit; run inside a full Git checkout')
desktop = root / 'apps/desktop'
electron = desktop / 'node_modules/.bin/electron'
main = desktop / 'build/main.js'
engine = root / 'build/native/wirescape-engine'
ui = root / 'apps/studio/dist/index.html'
for required in (electron, main, engine, ui):
    if not required.exists():
        raise SystemExit(f'Missing {required}: build the engine, npm ci and npm run build first')
home = Path.home()
command = ' '.join(shlex.quote(str(p)) for p in (electron, main))
command += ' --engine ' + shlex.quote(str(engine))
command += ' --confirm-audio --confirm-midi "$@"'
body = '#!/bin/sh\n# SPDX-License-Identifier: GPL-3.0-only\nexec ' + command + '\n'
template = (root / 'tools/pi/wirescape.desktop.in').read_text()
names = [f'wirescape-{sha7}'] + (['wirescape'] if make_default else [])
for name in names:
    launcher = home / '.local/bin' / name
    launcher.parent.mkdir(parents=True, exist_ok=True)
    launcher.write_text(body)
    launcher.chmod(0o755)
    destination = home / '.local/share/applications' / f'{name}.desktop'
    destination.parent.mkdir(parents=True, exist_ok=True)
    quoted = str(launcher).replace('\\', '\\\\').replace('"', '\\"')
    entry = template.replace('@LAUNCHER@', quoted)
    if name != 'wirescape':
        entry = entry.replace('Name=Wirescape\n', f'Name=Wirescape {sha7}\n')
    destination.write_text(entry)
    destination.chmod(0o644)
    print(f'Installed {destination} (owner-run launch includes device confirmation flags)')
if not make_default:
    print('Plain `wirescape` command not changed; pass --default to point it at this version')
PY
