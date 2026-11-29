# SPDX-License-Identifier: GPL-3.0-only
import os
import shutil
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / 'tools/pi/install-autostart.sh'
GIT_ENV = {'GIT_AUTHOR_NAME': 't', 'GIT_AUTHOR_EMAIL': 't@example.invalid',
           'GIT_COMMITTER_NAME': 't', 'GIT_COMMITTER_EMAIL': 't@example.invalid'}

# The installer writes an XDG autostart entry for the Pi/Linux desktop; it has no Windows
# counterpart (Windows uses the Start-menu shortcut from P1F). Linux CI and the Pi run it.
@unittest.skipIf(os.name == 'nt', 'Pi/Linux XDG autostart installer; covered on Linux and the Pi')
class PiAutostartTest(unittest.TestCase):
    def test_install_is_idempotent_and_remove_keeps_shared_launcher(self):
        with tempfile.TemporaryDirectory(prefix='wirescape home ') as temp:
            home = Path(temp)
            launcher = home / '.local/bin/wirescape'
            launcher.parent.mkdir(parents=True)
            launcher.write_text('#!/bin/sh\nexec true\n')
            launcher.chmod(0o755)
            env = {**os.environ, 'HOME': temp}
            def run(*args):
                return subprocess.run(['sh', str(SCRIPT), *args], env=env,
                    check=True, text=True, capture_output=True)
            destination = home / '.config/autostart/wirescape.desktop'
            run()
            self.assertTrue(destination.is_file())
            content = destination.read_text()
            self.assertIn(f'Exec="{launcher}"', content)
            first_stat = destination.stat().st_mtime_ns
            run()
            self.assertEqual(destination.read_text(), content)
            self.assertEqual(destination.stat().st_mtime_ns, first_stat)
            run('--remove')
            self.assertFalse(destination.exists())
            self.assertTrue(launcher.exists())


def make_checkout(parent: Path, name: str) -> tuple[Path, str]:
    """A throwaway git checkout with the files the installer requires; returns (path, sha7)."""
    checkout = parent / name
    for rel in ('tools/pi/install-desktop-entry.sh', 'tools/pi/install-autostart.sh',
                'tools/pi/uninstall.sh', 'tools/pi/wirescape.desktop.in'):
        (checkout / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(ROOT / rel, checkout / rel)
    for rel in ('apps/desktop/node_modules/.bin/electron', 'apps/desktop/build/main.js',
                'build/native/wirescape-engine', 'apps/studio/dist/index.html'):
        (checkout / rel).parent.mkdir(parents=True, exist_ok=True)
        (checkout / rel).write_text(name)
    env = {**os.environ, **GIT_ENV}
    for args in (['init', '-q'], ['add', 'tools'], ['commit', '-q', '-m', name]):
        subprocess.run(['git', '-C', str(checkout), *args], env=env, check=True, capture_output=True)
    sha7 = subprocess.run(['git', '-C', str(checkout), 'rev-parse', '--short=7', 'HEAD'],
                          env=env, check=True, text=True, capture_output=True).stdout.strip()
    return checkout, sha7


@unittest.skipIf(os.name == 'nt', 'Pi/Linux launcher installer; covered on Linux and the Pi')
class PiLauncherTest(unittest.TestCase):
    def setUp(self):
        self._temp = tempfile.TemporaryDirectory(prefix='wirescape home ')
        self.addCleanup(self._temp.cleanup)
        self.temp = Path(self._temp.name)
        self.home = self.temp / 'home'
        self.home.mkdir()
        self.env = {**os.environ, 'HOME': str(self.home)}
        self.a, self.sha_a = make_checkout(self.temp / 'a folder', 'one')
        self.b, self.sha_b = make_checkout(self.temp / 'b folder', 'two')
        self.assertNotEqual(self.sha_a, self.sha_b)
        self.patches = self.home / '.config/wirescape-desktop/patches/mine.json'
        self.patches.parent.mkdir(parents=True)
        self.patches.write_text('{}')

    def run_script(self, checkout, script, *args):
        return subprocess.run(['sh', str(checkout / 'tools/pi' / script), *args], env=self.env,
                              check=True, text=True, capture_output=True).stdout

    def entries(self):
        return sorted(p.name for d in ('.local/bin', '.local/share/applications')
                      if (self.home / d).is_dir() for p in (self.home / d).iterdir())

    def test_two_checkouts_install_side_by_side_without_moving_default(self):
        self.run_script(self.a, 'install-desktop-entry.sh')
        self.run_script(self.b, 'install-desktop-entry.sh')
        self.assertEqual(self.entries(), sorted([
            f'wirescape-{self.sha_a}', f'wirescape-{self.sha_a}.desktop',
            f'wirescape-{self.sha_b}', f'wirescape-{self.sha_b}.desktop']))
        launcher = self.home / f'.local/bin/wirescape-{self.sha_a}'
        self.assertIn(str(self.a), launcher.read_text())
        self.assertTrue(os.access(launcher, os.X_OK))
        self.assertNotIn(str(self.a), (self.home / f'.local/bin/wirescape-{self.sha_b}').read_text())

    def test_default_flag_moves_plain_alias(self):
        self.run_script(self.a, 'install-desktop-entry.sh', '--default')
        self.assertIn(str(self.a), (self.home / '.local/bin/wirescape').read_text())
        self.run_script(self.b, 'install-desktop-entry.sh')
        self.assertIn(str(self.a), (self.home / '.local/bin/wirescape').read_text())
        self.run_script(self.b, 'install-desktop-entry.sh', '--default')
        self.assertIn(str(self.b), (self.home / '.local/bin/wirescape').read_text())
        self.assertTrue((self.home / '.local/share/applications/wirescape.desktop').is_file())

    def test_uninstall_removes_only_its_own_entries(self):
        self.run_script(self.a, 'install-desktop-entry.sh')
        self.run_script(self.b, 'install-desktop-entry.sh')
        self.run_script(self.a, 'uninstall.sh')
        self.assertEqual(self.entries(), sorted([f'wirescape-{self.sha_b}', f'wirescape-{self.sha_b}.desktop']))
        self.assertTrue(self.a.is_dir() and self.b.is_dir() and self.patches.is_file())
        self.run_script(self.a, 'uninstall.sh')  # nothing left to remove; still fine

    def test_uninstall_keeps_default_and_autostart_pointing_elsewhere(self):
        self.run_script(self.a, 'install-desktop-entry.sh')
        self.run_script(self.b, 'install-desktop-entry.sh', '--default')
        self.run_script(self.b, 'install-autostart.sh')
        autostart = self.home / '.config/autostart/wirescape.desktop'
        self.run_script(self.a, 'uninstall.sh')
        self.assertTrue(autostart.is_file())
        self.assertTrue((self.home / '.local/bin/wirescape').is_file())
        self.run_script(self.b, 'uninstall.sh')
        self.assertFalse(autostart.exists())
        self.assertEqual(self.entries(), [])
        self.assertTrue(self.patches.is_file() and self.b.is_dir())

if __name__ == '__main__':
    unittest.main()
