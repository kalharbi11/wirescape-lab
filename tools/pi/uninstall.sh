#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Owner-run, per-user. Removes only the launchers, menu entries and autostart entry that point into
# this checkout. Never deletes the checkout, patches or other shared data; never uses sudo.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
python3 - "$root" <<'PY'
from pathlib import Path
import shlex
import sys

root = Path(sys.argv[1]).resolve()
home = Path.home()
bin_dir = home / '.local/bin'
apps = home / '.local/share/applications'
autostart = home / '.config/autostart/wirescape.desktop'


def points_into_root(launcher: Path) -> bool:
    try:
        lines = launcher.read_text(encoding='utf-8').splitlines()
    except (OSError, UnicodeDecodeError):
        return False
    for line in lines:
        if not line.startswith('exec '):
            continue
        try:
            tokens = shlex.split(line[5:])
        except ValueError:
            return False
        return bool(tokens) and Path(tokens[0]).is_relative_to(root)
    return False


removed = []
if bin_dir.is_dir():
    for launcher in sorted(bin_dir.glob('wirescape*')):
        if launcher.is_file() and not launcher.is_symlink() and points_into_root(launcher):
            launcher.unlink()
            (apps / f'{launcher.name}.desktop').unlink(missing_ok=True)
            removed.append(launcher)
            print(f'Removed {launcher} and its menu entry')
if autostart.is_file() and any(f'"{r}"' in autostart.read_text(encoding='utf-8') for r in removed):
    autostart.unlink()
    print(f'Removed {autostart}')
if not removed:
    print('Nothing installed from this checkout; no changes made')
print(f'Left {root} and ~/.config/wirescape-desktop untouched; delete the folder yourself if you want.')
PY
