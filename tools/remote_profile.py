"""Generate individual credentials and install only the remote MQTT profile over USB."""
import argparse
import csv
import hashlib
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

from provision import SIZE, install


def create_keys(folder):
    folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    for name in ("operator", "device"):
        path = folder / (name + ".txt")
        if not path.exists():
            with path.open("x") as f:
                f.write(secrets.token_hex(32) + "\n")
        secret = path.read_text().strip()
        if len(secret) != 64 or not all(c in "0123456789abcdef" for c in secret):
            raise ValueError(f"Bad key file {path}")
        if name == "device":
            (folder / "device.sha256").write_text(hashlib.sha256(secret.encode()).hexdigest() + "\n")
        else:
            # Keep the original offline seed so enrolled boards need no NVS rewrite.
            pairing = folder / "pairing.hex"
            pairing.write_text(setup_key(secret).hex() + "\n")
            pairing.chmod(0o600)
    return (folder / "device.txt").read_text().strip()


def setup_key(operator):
    return HKDF(algorithm=hashes.SHA256(), length=32, salt=b"lab/v1/agitator/agitator-01",
                info=b"wifi-setup-v1").derive(operator.encode())


def build(folder, key, operator):
    ble_key = setup_key(operator)
    with (folder / "network.csv").open("w", newline="") as f:
        csv.writer(f).writerows([
            ["key","type","encoding","value"], ["labnet","namespace","",""],
            ["id","data","string","agitator-01"],
            ["host","data","string","frigate.polzaoil.ru"],
            ["port","data","u16",5443],
            ["ntp","data","string","pool.ntp.org"],
            ["token","data","string",key],
            ["setup","data","hex2bin",ble_key.hex()],
        ])
    result = subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
                             "network.csv", "network.bin", hex(SIZE)], cwd=folder, capture_output=True)
    image = folder / "network.bin"
    if (result.returncode or not image.exists() or image.stat().st_size != SIZE or
            key.encode() not in image.read_bytes() or ble_key not in image.read_bytes()):
        raise ValueError("Remote profile generation failed")
    return image


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chip", choices=("esp32c3", "esp32c6"), default="esp32c3")
    parser.add_argument("--keys", type=Path, default=Path.home()/".config/lab/agitator-01")
    parser.add_argument("--port", help="Omit to prepare server credentials only. Disconnect VMOT before flashing.")
    opts = parser.parse_args()
    key = create_keys(opts.keys)
    with tempfile.TemporaryDirectory() as work:
        image = build(Path(work), key, (opts.keys / "operator.txt").read_text().strip())
        if opts.port:
            install(Path(work), opts.port, image, opts.chip)
        else:
            print("Remote profile validated. No device accessed. Keys in", opts.keys)
