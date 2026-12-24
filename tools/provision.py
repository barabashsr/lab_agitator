"""Prepare the agitator's isolated labnet partition in an ESP-IDF 5.4 shell."""
import argparse
import csv
from getpass import getpass
import os
from pathlib import Path
import re
import ssl
import subprocess
import sys
import tempfile

from cryptography import x509
from cryptography.x509.oid import NameOID

SIZE = 0x8000
OFFSET = 0x3F8000


def prepare(folder, device, host, port, ntp, ssid, password, ca, cert, key):
    """Generate an NVS image in a private temporary directory. Never log the fields."""
    if not re.fullmatch(r"[a-z0-9_-]{1,32}", device):
        raise ValueError("Use 1–32 lowercase letters, digits, hyphens or underscores for the device ID")
    for addr in (host, ntp):
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9.-]{0,126}", addr):
            raise ValueError("Enter a host name without a scheme, port or path")
    if not 1 <= port <= 65535:
        raise ValueError("Invalid MQTT port")
    for name, value, low, high in (("SSID", ssid, 1, 32), ("passphrase", password, 8, 63)):
        if not low <= len(value.encode()) <= high or any(x in value for x in "\0\r\n"):
            raise ValueError(f"{name} must be {low}–{high} bytes without NUL or line breaks")
    for path in (ca, cert, key):
        data = path.read_bytes()
        if not data.startswith(b"-----BEGIN ") or len(data) > 3999 or b"\x00" in data:
            raise ValueError("Use PEM files of at most 3999 bytes")
    leaf = x509.load_pem_x509_certificate(cert.read_bytes())
    cn = leaf.subject.get_attributes_for_oid(NameOID.COMMON_NAME)
    if len(cn) != 1 or cn[0].value != device:
        raise ValueError("The client certificate CN must equal the device ID")
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.load_verify_locations(cafile=str(ca))
    context.load_cert_chain(str(cert), str(key), password=b"")
    subprocess.run(["openssl", "verify", "-purpose", "sslclient", "-CAfile", ca, cert],
                   stdout=subprocess.DEVNULL, check=True)
    source = folder / "network.csv"
    with source.open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerow(["key", "type", "encoding", "value"])
        writer.writerow(["labnet", "namespace", "", ""])
        for name, value in (("id", device), ("host", host), ("ntp", ntp),
                            ("ssid", ssid), ("pass", password)):
            writer.writerow([name, "data", "string", value])
        writer.writerow(["port", "data", "u16", port])
        for name, path in (("ca", ca), ("cert", cert), ("key", key)):
            writer.writerow([name, "file", "string", path.resolve()])
    command = [sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
               source.name, "network.bin", hex(SIZE)]
    result = subprocess.run(command, cwd=folder, capture_output=True)
    image = folder / "network.bin"
    if result.returncode or not image.exists() or image.stat().st_size != SIZE:
        raise ValueError("NVS generation failed. Use the project's ESP-IDF Python environment.")
    return image


def install(folder, port, image, chip="esp32c3"):
    if chip not in ("esp32c3", "esp32c6"):
        raise ValueError("Unsupported chip")
    # Read the actual table before writing. An older build has no labnet partition.
    sys.path.insert(0, str(Path(os.environ["IDF_PATH"]) / "components/partition_table"))
    import gen_esp32part as parts
    def tool(before, after, *args):
        subprocess.run([sys.executable, "-m", "esptool", "--chip", chip, "--port", port,
                        "--before", before, "--after", after, *args], check=True)

    table = folder / "table.bin"
    tool("usb_reset", "no_reset", "read_flash", "0x8000", "0x1000", table)
    try:
        layout = parts.PartitionTable.from_binary(table.read_bytes())
        layout.verify()
        entry = layout.find_by_name("labnet")
        if not entry or (entry.type, entry.subtype, entry.offset, entry.size, entry.readonly) != (
                1, 2, OFFSET, SIZE, True):
            raise ValueError("Unexpected partition layout. No network settings written.")
        if image is None:
            tool("no_reset", "no_reset", "erase_region", hex(OFFSET), hex(SIZE))
        else:
            tool("no_reset", "no_reset", "write_flash", hex(OFFSET), image)
            tool("no_reset", "no_reset", "verify_flash", hex(OFFSET), image)
    finally:
        # esptool 4.11 disables watchdog reset on the C6 USB Serial/JTAG port.
        tool("no_reset", "hard_reset" if chip == "esp32c6" else "watchdog_reset", "flash_id")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chip", choices=("esp32c3", "esp32c6"), default="esp32c3")
    parser.add_argument("--device", default="agitator-01")
    parser.add_argument("--broker", help="DNS name matching the server certificate")
    parser.add_argument("--mqtt-port", type=int, default=8883)
    parser.add_argument("--ntp", help="NTP host, defaults to the broker host")
    for opt in ("ca", "cert", "key"):
        parser.add_argument("--" + opt, type=Path)
    parser.add_argument("--port", help="USB serial port. Omit for a dry run. Disconnect VMOT first.")
    parser.add_argument("--clear", action="store_true", help="Erase only labnet and reboot")
    args = parser.parse_args()
    if args.clear and not args.port:
        parser.error("--clear requires --port")
    if not args.clear and not all((args.broker, args.ca, args.cert, args.key)):
        parser.error("Provide --broker, --ca, --cert and --key")
    os.umask(0o077)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        image = None
        if not args.clear:
            image = prepare(folder, args.device, args.broker, args.mqtt_port, args.ntp or args.broker,
                            input("Wi-Fi SSID: "), getpass("Wi-Fi passphrase: "),
                            args.ca, args.cert, args.key)
        if args.port:
            install(folder, args.port, image, args.chip)
        else:
            print("Validated the configuration and generated a temporary image. No device accessed.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Provisioning failed: {error}")
