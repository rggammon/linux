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
        camera.args = type("Args", (), {
            "test_timeout": 5, "watchdog": None, "watchdog_expire": False})()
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
        camera.watchdog_pid = None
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

    def test_watchdog_recovery_checks_live_shell_at_correct_baud(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.args = type("Args", (), {"camera_ip": "192.168.50.6"})()
        camera.shell = unittest.mock.Mock()
        camera.state = "openipc"
        camera.watchdog_pid = 123
        camera.probe = unittest.mock.Mock(return_value=b"root@openipc-gm8126:~# ")
        camera.check_sd = unittest.mock.Mock()
        def recovered(**kwargs):
            camera.state = "stock"
            camera.watchdog_pid = None
        camera.wait_watchdog = unittest.mock.Mock(side_effect=recovered)
        response = unittest.mock.MagicMock()
        response.__enter__.return_value.status = 200
        with patch("bbt.subprocess.run") as run, \
                patch("bbt.urllib.request.build_opener") as opener:
            run.return_value.returncode = 0
            opener.return_value.open.return_value = response
            camera.restore_stock()
        camera.probe.assert_called_once_with(115200, 3)
        camera.check_sd.assert_called_once()
        camera.shell.run.assert_called_once_with("kill -STOP 123", 5)
        camera.wait_watchdog.assert_called_once_with(force_vendor=False)

    def test_watchdog_reset_already_consumed_by_failed_test(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.args = type("Args", (), {"camera_ip": "192.168.50.6"})()
        camera.shell = unittest.mock.Mock()
        camera.state = "openipc"
        camera.watchdog_pid = 123
        camera.probe = unittest.mock.Mock(side_effect=[b"", b"\n# "])
        camera.read = unittest.mock.Mock()
        camera.check_sd = unittest.mock.Mock()
        response = unittest.mock.MagicMock()
        response.__enter__.return_value.status = 200
        with patch("bbt.subprocess.run") as run, \
                patch("bbt.urllib.request.build_opener") as opener:
            run.return_value.returncode = 0
            opener.return_value.open.return_value = response
            camera.restore_stock()
        self.assertEqual(camera.probe.call_args_list, [
            unittest.mock.call(115200, 3), unittest.mock.call(38400, 3)])
        camera.read.assert_not_called()
        camera.check_sd.assert_not_called()
        camera.shell.send.assert_not_called()
        self.assertEqual(camera.state, "stock")
        self.assertIsNone(camera.watchdog_pid)

    def test_watchdog_proof_does_not_run_test_or_install_modules(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.args = type("Args", (), {"watchdog": 25, "watchdog_expire": True})()
        camera.shell = unittest.mock.Mock()
        camera.shell.run.side_effect = ["7.3.9-gabc", "kernel log"]
        camera.start_watchdog = unittest.mock.Mock()
        camera.expire_watchdog = unittest.mock.Mock(return_value=40.0)
        camera.fetch = unittest.mock.Mock()
        with tempfile.TemporaryDirectory() as directory:
            camera.logdir = Path(directory)
            camera.test({"release": "7.3.9-gabc"}, "must-not-run.sh", "abc")
            result = bbt.json.loads((camera.logdir / "watchdog.json").read_text())
        self.assertFalse(result["test_script_run"])
        camera.fetch.assert_not_called()
        camera.start_watchdog.assert_called_once()
        camera.expire_watchdog.assert_called_once()
        self.assertEqual(camera.shell.run.call_args_list, [
            unittest.mock.call("uname -r"), unittest.mock.call("dmesg", 30)])

    def test_expiry_stops_only_known_feeder_before_waiting(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.watchdog_pid = 123
        camera.shell = unittest.mock.Mock()
        camera.wait_watchdog = unittest.mock.Mock(return_value=40.0)
        self.assertEqual(camera.expire_watchdog(), 40.0)
        camera.shell.run.assert_called_once_with("kill -STOP 123", 5)
        camera.wait_watchdog.assert_called_once()

    def test_expiry_observes_autoboot_without_sending_commands(self):
        camera = bbt.Camera.__new__(bbt.Camera)
        camera.args = type("Args", (), {"watchdog": 25})()
        camera.shell = unittest.mock.Mock()
        camera.read = unittest.mock.Mock()
        camera.catch_uboot = unittest.mock.Mock()
        camera.watchdog_pid = 123
        with patch("bbt.time.sleep"):
            camera.wait_watchdog()
        camera.read.assert_has_calls([
            unittest.mock.call([b"Hit Ctrl-C"], 70),
            unittest.mock.call([bbt.STOCK], 180)])
        camera.shell.send.assert_not_called()
        camera.catch_uboot.assert_not_called()
        self.assertEqual(camera.state, "stock")
        self.assertIsNone(camera.watchdog_pid)

if __name__ == "__main__":
    unittest.main()
