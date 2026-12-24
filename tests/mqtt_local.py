"""Loopback-only mTLS integration test with real Mosquitto and the C++ encoder."""
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess as sp
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.provision import prepare


def run(*args, **kwargs):
    return sp.run(args, check=True, capture_output=True, timeout=30, **kwargs).stdout


def identity(name, purpose):
    run("openssl", "req", "-new", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
        "-noenc", "-subj", f"/CN={name}", "-keyout", f"{name}.key", "-out", "request.csr")
    ext = f"extendedKeyUsage={purpose}\nbasicConstraints=CA:FALSE\n"
    if purpose == "serverAuth":
        ext += "subjectAltName=IP:127.0.0.1,DNS:localhost\n"
    Path("identity.ext").write_text(ext)
    run("openssl", "x509", "-req", "-in", "request.csr", "-CA", "ca.pem", "-CAkey", "ca.key",
        "-CAcreateserial", "-days", "1", "-extfile", "identity.ext", "-out", f"{name}.pem")


def test(folder):
    run("clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", ROOT / "main",
        ROOT / "tests/telemetry.cpp", "-o", "samples")
    frames = run("./samples").splitlines()
    assert frames == (ROOT / "docs/examples/agitator-v1.ndjson").read_bytes().splitlines(), \
        "Update the lab integration fixture when changing the wire format"
    data = [json.loads(frame) for frame in frames]
    assert [s["state"] for s in data] == ["stopped", "playing", "paused", "playing", "stopped"]
    assert [s["run"] for s in data] == [0, 1, 1, 1, 1]
    assert [s["seq"] for s in data] == list(range(1, 6))
    assert data[0]["temp_c"] is None and data[1]["temp_c"] == 23.1
    assert data[1]["interval_elapsed_ms"] == data[2]["interval_elapsed_ms"] == 1000
    assert all(s["rpm_tenths"] == -219 and s["duration_s"] == 410 for s in data)
    assert data[2]["pulses"] == data[1]["pulses"] and data[-1]["active_ms"] == 0
    run("openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
        "-noenc", "-subj", "/CN=Temporary test CA", "-days", "1", "-addext",
        "basicConstraints=critical,CA:TRUE", "-keyout", "ca.key", "-out", "ca.pem")
    device = "agitator-01"
    identity("localhost", "serverAuth")
    identity(device, "clientAuth")
    identity("lab-core", "clientAuth")
    files = [Path("ca.pem"), Path(device+".pem"), Path(device+".key")]
    setting = ("localhost", 8883, "localhost", "Test, SSID", "test-only,key")
    image = prepare(folder, device, *setting, *files)
    assert image.stat().st_size == 0x8000 and b"test-only,key" in image.read_bytes()
    try:
        prepare(folder, "wrong-id", *setting, *files)
        raise AssertionError("Certificate CN mismatch accepted")
    except ValueError as error:
        assert "CN" in str(error)
    print("Validated five firmware samples and the temporary NVS image.")
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    prefix = "lab/v1/agitator/" + device
    state, availability = prefix + "/state", prefix + "/availability"
    Path("acl").write_text(f"""user {device}
topic write {state}
topic write {availability}
user lab-core
topic read {prefix}/#
""")
    Path("test.conf").write_text(f"""listener {port} 127.0.0.1
allow_anonymous false
cafile ca.pem
certfile localhost.pem
keyfile localhost.key
require_certificate true
use_identity_as_username true
acl_file acl
persistence false
""")
    common = ["-h", "127.0.0.1", "-p", port, "--cafile", "ca.pem"]
    def client(binary, name):
        return [binary, *common, "--cert", name+".pem", "--key", name+".key"]
    pub = client("mosquitto_pub", device)
    sub = client("mosquitto_sub", "lab-core") + ["-W", "4"]
    broker_bin = shutil.which("mosquitto") or "/usr/local/sbin/mosquitto"
    broker = sp.Popen([broker_bin, "-c", "test.conf"], stderr=sp.PIPE)
    sender = reader = None
    try:
        for _ in range(50):
            if broker.poll() is not None:
                raise RuntimeError(broker.stderr.read().decode())
            try:
                run(*pub, "-t", availability, "-m", "online", "-q", "1", "-r")
                break
            except sp.CalledProcessError:
                time.sleep(.1)
        assert run(*sub, "-t", availability, "-C", "1").strip() == b"online"
        unauth = sp.run(["mosquitto_pub", *common, "-q", "1", "-t", state, "-m", "bad"],
                        capture_output=True, timeout=6)
        assert unauth.returncode != 0
        reader = sp.Popen([*sub, "-t", state, "-C", "5"], stdout=sp.PIPE)
        time.sleep(.3)
        sender = sp.Popen([*pub, "-i", device, "-t", state, "-l", "--will-topic", availability,
                           "--will-payload", "offline", "--will-qos", "1", "--will-retain"],
                          stdin=sp.PIPE)
        sender.stdin.write(b"\n".join(frames)+b"\n")
        sender.stdin.flush()
        assert reader.communicate(timeout=6)[0].splitlines() == frames
        sender.kill()
        sender.wait(timeout=3)
        time.sleep(.2)
        assert run(*sub, "-t", availability, "-C", "1").strip() == b"offline"
        # A subscriber has no write permission, even with a valid certificate.
        run(*client("mosquitto_pub", "lab-core"), "-t", availability, "-m", "forged", "-q", "1", "-r")
        assert run(*sub, "-t", availability, "-C", "1").strip() == b"offline"
        print("Loopback mTLS, access rules, five live messages and retained offline will passed.")
    finally:
        for process in (sender, reader, broker):
            if process and process.poll() is None:
                process.terminate()
                process.wait(timeout=4)


if __name__ == "__main__":
    os.umask(0o077)
    with tempfile.TemporaryDirectory() as tmp:
        os.chdir(tmp)
        test(Path(tmp))
