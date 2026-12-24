"""Use real ESP-IDF partition tables with a simulated USB transport."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


@unittest.skipUnless(os.environ.get("IDF_PATH"), "Activate ESP-IDF for partition checks")
class ProvisionTest(unittest.TestCase):
    def setUp(self):
        from tools import provision
        self.install = provision.install
        with patch.object(sys, "path", sys.path.copy()):
            sys.path.insert(0, str(Path(os.environ["IDF_PATH"]) / "components/partition_table"))
            import gen_esp32part
        self.table = gen_esp32part.PartitionTable
        self.layout = (Path(__file__).resolve().parents[1] / "partitions.csv").read_text()
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.image = self.folder / "network.bin"

    def simulate(self, layout, image, failure=None, chip="esp32c3"):
        calls = self.calls = []
        table = self.table.from_csv(layout).to_binary()

        def usb(command, check):
            self.assertTrue(check)
            self.assertEqual(command[1:7], ["-m", "esptool", "--chip", chip, "--port", "mock"])
            operation, *args = command[11:]
            calls.append((operation, *args))
            if operation == "read_flash":
                self.assertEqual(args[:2], ["0x8000", "0x1000"])
                args[2].write_bytes(table.ljust(4096, b"\xff"))
            if operation == "flash_id":
                self.assertEqual(command[10], "hard_reset" if chip == "esp32c6" else "watchdog_reset")
            if operation == failure:
                raise subprocess.CalledProcessError(1, command)

        with patch("subprocess.run", side_effect=usb), patch.object(sys, "path", sys.path.copy()):
            self.install(self.folder, "mock", image, chip)

    def test_xiao(self):
        self.simulate(self.layout, self.image, chip="esp32c6")
        self.assertEqual(self.calls[1][0], "write_flash")
        self.assertEqual(self.calls[2][0], "verify_flash")

    def test_write_and_verify_only_labnet(self):
        self.simulate(self.layout, self.image)
        self.assertEqual(self.calls[1:], [("write_flash", "0x3f8000", self.image),
                                         ("verify_flash", "0x3f8000", self.image),
                                         ("flash_id",)])

    def test_clear_only_labnet(self):
        self.simulate(self.layout, None)
        self.assertEqual(self.calls[1:], [("erase_region", "0x3f8000", "0x8000"), ("flash_id",)])

    def test_refuse_incompatible_layouts(self):
        for layout in (self.layout.split("labnet")[0], self.layout.replace("readonly", ""),
                       self.layout.replace("0x3f8000", "0x3f0000")):
            for image in (self.image, None):
                with self.subTest(layout=layout, clear=image is None):
                    with self.assertRaisesRegex(ValueError, "Unexpected partition layout"):
                        self.simulate(layout, image)
                    self.assertEqual(self.calls[1:], [("flash_id",)])

    def test_failed_verify_still_requests_reboot(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.simulate(self.layout, self.image, failure="verify_flash")
        self.assertEqual(self.calls[-1], ("flash_id",))
