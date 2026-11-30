import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import device


class DeviceTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="r36s test ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.ports = self.root / "ports"
        self.ports.mkdir()
        self.bundle = self.root / "bundle"
        payload = self.bundle / "payload"
        payload.mkdir(parents=True)
        self.name = "r36s-test"
        executable = payload / self.name
        executable.write_text("#!/bin/sh\nexit 0\n")
        executable.chmod(0o755)
        run = payload / "run.sh"
        run.write_text('#!/bin/sh\ncd "$(dirname "$0")"\nexec ./r36s-test "$@"\n')
        run.chmod(0o755)
        self.program = {
            "format": 1, "name": self.name, "mode": "gles", "title": "A & B", "ports": True,
            "files": {path.name: device.digest(path) for path in payload.iterdir()},
        }
        (self.bundle / "manifest.json").write_text(json.dumps(self.program))
        self.launcher = self.ports / f"{self.name}.sh"
        self.menu = self.ports / "gamelist.xml"
        self.capture = self.root / "capture.bmp"

    def test_corrupt_or_extra_payload(self):
        self.assertEqual(device.verify(self.bundle), self.program)
        extra = self.bundle / "payload" / "extra"
        extra.touch()
        with self.assertRaisesRegex(ValueError, "different files"):
            device.verify(self.bundle)
        extra.unlink()
        (self.bundle / "payload" / self.name).write_text("bad")
        with self.assertRaisesRegex(ValueError, "invalid payload"):
            device.verify(self.bundle)

    def test_install_and_retry_keep_save_and_menu_metadata(self):
        port = self.ports / self.name
        port.mkdir()
        save = port / "best.sav"
        save.write_bytes(b"legacy save")
        self.launcher.write_bytes(b"legacy launcher")
        original = b'<gameList>\n<game><path>./old.sh</path><playcount>7</playcount></game>\n'
        self.menu.write_bytes(original + b"</gameList>\n")
        with patch.object(device, "smoke"):
            device.install(self.bundle, self.program, self.ports, True, self.capture)
            first_menu = self.menu.read_bytes()
            device.install(self.bundle, self.program, self.ports, True, self.capture)
        subprocess.run([self.launcher, "--self-test"], check=True)
        self.assertEqual(save.read_bytes(), b"legacy save")
        self.assertTrue(first_menu.startswith(original))
        self.assertEqual(first_menu.count(b"./r36s-test.sh"), 1)
        self.assertIn(b"A &amp; B", first_menu)
        self.assertEqual(self.menu.read_bytes(), first_menu)
        self.assertEqual(len(list((port / ".releases").iterdir())), 1)
        self.assertIn(b"legacy launcher",
                      [item.read_bytes() for item in (port / ".backups").glob("*/*.sh")])

    def test_diagnostic_and_legacy_bundles_cannot_install_in_ports(self):
        legacy = dict(self.program)
        del legacy["ports"]
        for program in (dict(self.program, ports=False), legacy):
            (self.bundle / "manifest.json").write_text(json.dumps(program))
            verified = device.verify(self.bundle)
            with patch.object(device.subprocess, "run") as run:
                with self.assertRaisesRegex(ValueError, "has no Ports release"):
                    device.install(self.bundle, verified, self.ports, False, self.capture)
                run.assert_not_called()
            self.assertEqual(list(self.ports.iterdir()), [])

    def test_failed_launcher_restores_old_entry(self):
        previous = b"legacy launcher"
        self.launcher.write_bytes(previous)
        original = b"<gameList />\n"
        self.menu.write_bytes(original)
        with patch.object(device, "smoke", side_effect=[None, RuntimeError("bad launcher")]):
            with self.assertRaisesRegex(RuntimeError, "bad launcher"):
                device.install(self.bundle, self.program, self.ports, True, self.capture)
        self.assertEqual(self.launcher.read_bytes(), previous)
        self.assertEqual(self.menu.read_bytes(), original)

    def test_failed_registration_removes_new_launcher(self):
        with patch.object(device, "smoke"):
            with self.assertRaises(FileNotFoundError):
                device.install(self.bundle, self.program, self.ports, True, self.capture)
        self.assertFalse(self.launcher.exists())

    def test_stale_update_keeps_latest_menu(self):
        self.menu.write_bytes(b"newer")
        with self.assertRaisesRegex(RuntimeError, "changed"):
            device.atomic_write(self.menu, b"overwrite", 0o644, expected=b"older")
        self.assertEqual(self.menu.read_bytes(), b"newer")


if __name__ == "__main__":
    unittest.main()
