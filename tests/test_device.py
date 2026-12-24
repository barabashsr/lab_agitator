"""Exercise the USB helper with a fake esptool and no hardware."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class DeviceTest(unittest.TestCase):
    def test_verify_only(self):
        helper = Path(__file__).resolve().parents[1] / "tools/device.sh"
        with tempfile.TemporaryDirectory() as work:
            build = Path(work)
            (build / "project_description.json").write_text('{"target":"esp32c6"}')
            for name in ("flash_args", "lab_agitator.bin", "partition_table/partition-table.bin",
                         "bootloader/bootloader.bin"):
                (build / name).parent.mkdir(exist_ok=True)
                (build / name).write_bytes(b"fixture")
            (build / "esptool.py").write_text(
                "import json, sys\n"
                "with open('calls', 'a') as log: print(json.dumps(sys.argv[1:]), file=log)\n"
            )
            env = dict(os.environ, AGITATOR_BUILD_DIR=work, PYTHONPATH=work,
                       IDF_PYTHON_ENV_PATH=sys.prefix, AGITATOR_CHIP="esp32c3")
            args = [helper, "verify", "mock"]
            rejected = subprocess.run(args, env=env, capture_output=True)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn(b"Build target does not match", rejected.stderr)
            self.assertFalse((build / "calls").exists())

            env["AGITATOR_CHIP"] = "esp32c6"
            subprocess.run(args, env=env, check=True, capture_output=True)
            calls = (build / "calls").read_text().splitlines()
            self.assertEqual(len(calls), 1)
            self.assertEqual(json.loads(calls[0]), [
                "--chip", "esp32c6", "--port", "mock", "-b", "460800",
                "--before", "default_reset", "--after", "hard_reset", "verify_flash", "@flash_args",
            ])
