"""Host-only checks: python3 -m unittest discover -s tv-ip862ic/tools -p test_bbt.py."""
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import bbt
from oipcshell import Shell


class ShellTests(unittest.TestCase):
    def shell(self):
        sh = Shell.__new__(Shell)
        sh.log = io.BytesIO()
        return sh

    def test_completion_cannot_match_echo_and_nonzero_is_error(self):
        sh = self.shell()
        sent = []
        sh.send = sent.append
        mark = "__END0123456789abcdef__"
        def read(patterns, timeout):
            echoed = (sent[0] + "\r\n").encode()
            self.assertIsNone(patterns[0].search(echoed))
            return echoed + b"bad test\r\n" + mark.encode() + b":7\r\n"
        sh._read = read
        with patch("oipcshell.secrets.token_hex", return_value="0123456789abcdef"):
            with self.assertRaisesRegex(RuntimeError, r"failed \(7\)"):
                sh.run("false")

    def test_missing_completion_is_timeout(self):
        sh = self.shell()
        sh.s = io.BytesIO(b"still booting")
        with self.assertRaises(TimeoutError):
            sh._read([b"never"], 0.001)
        self.assertEqual(sh.log.getvalue(), b"still booting")


class RecoveryTests(unittest.TestCase):
    def test_sd_flag_is_not_removed_and_card_is_unmounted_on_failure(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.shell = unittest.mock.Mock()
        camera.shell.run.side_effect = [
            "/dev/mmcblk0p1 /mnt/usb vfat rw 0 0", RuntimeError("flag present"), ""]
        with self.assertRaisesRegex(RuntimeError, "flag present"):
            camera.check_sd()
        self.assertEqual(camera.shell.run.call_args_list, [
            unittest.mock.call("cat /proc/mounts"),
            unittest.mock.call("test ! -e /mnt/usb/openipc/BOOT"),
            unittest.mock.call("umount /dev/mmcblk0p1")])

    def test_test_failure_still_collects_dmesg(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.args = type("Args", (), {"test_timeout": 5})()
        camera.shell = unittest.mock.Mock()
        camera.shell.run.side_effect = ["7.3.9-gabc", "", "", RuntimeError("bad test"), "kernel log"]
        camera.fetch = unittest.mock.Mock()
        with tempfile.TemporaryDirectory() as directory:
            camera.logdir = Path(directory)
            with self.assertRaisesRegex(RuntimeError, "bad test"):
                camera.test({"release": "7.3.9-gabc", "files": {"modules-test": "abc"}},
                            "test.sh", "abc")
            self.assertEqual((camera.logdir / "dmesg.log").read_text(), "kernel log\n")
        camera.shell.s.write.assert_called_once_with(b"\x03")

    def test_sd_flag_failure_forces_vendor_and_remains_failure(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.args = type("Args", (), {"camera_ip": "192.168.50.6"})()
        camera.shell = unittest.mock.Mock()
        camera.check_sd = unittest.mock.Mock(side_effect=RuntimeError("SD flag present"))
        camera.state = "openipc"
        camera.probe = unittest.mock.Mock(return_value=b"root@openipc-gm8126:~# ")
        camera.catch_uboot = unittest.mock.Mock()
        camera.read = unittest.mock.Mock()
        response = unittest.mock.MagicMock()
        response.__enter__.return_value.status = 200
        with patch("bbt.time.sleep"), patch("bbt.subprocess.run") as run, \
                patch("bbt.urllib.request.build_opener") as opener:
            run.return_value.returncode = 0
            opener.return_value.open.return_value = response
            with self.assertRaisesRegex(RuntimeError, "Stock restored, but SD safety"):
                camera.restore_stock()
        camera.catch_uboot.assert_called_once()
        camera.shell.send.assert_any_call("run boot_vendor")


if __name__ == "__main__":
    unittest.main()
