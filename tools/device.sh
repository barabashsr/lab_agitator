#!/bin/bash
# ESP-IDF 5.4 / esptool 4.x. Run from any directory.
set -eo pipefail
cd "$(dirname "$0")/.."
mode=${1:-check}
case "$mode" in check|flash|monitor|idle) ;; *) echo "Usage: $0 [check|flash|monitor|idle] [port]" >&2; exit 2;; esac
python_bin="${IDF_PYTHON_ENV_PATH:-$HOME/.espressif/python_env/idf5.4_py3.14_env}/bin/python"
if [[ ! -x "$python_bin" ]]; then python_bin=python3; fi
if [[ -n "$2" ]]; then
    port=$2
else
    port=$("$python_bin" - <<'PY'
from serial.tools.list_ports import comports
ports=[p.device for p in comports() if (p.vid,p.pid)==(0x303a,0x1001)]
if len(ports)!=1:
    raise SystemExit("Expected one Espressif native USB board. Specify the port explicitly.")
print(ports[0])
PY
)
fi
if [[ "$mode" == monitor || "$mode" == idle ]]; then
    exec "$python_bin" tools/status.py "$mode" "$port"
fi
build_dir=${AGITATOR_BUILD_DIR:-build}
chip=${AGITATOR_CHIP:-esp32c3}
case "$chip" in esp32c3|esp32c6) ;; *) echo "Unsupported chip: $chip" >&2; exit 2;; esac
if [[ "$mode" == flash ]]; then
    "$python_bin" - "$build_dir/project_description.json" "$chip" <<'PY'
import json,sys
with open(sys.argv[1]) as f:
    if json.load(f)['target']!=sys.argv[2]:
        sys.exit("Build target does not match AGITATOR_CHIP. No board accessed.")
PY
fi
tool=("$python_bin" -m esptool --chip "$chip" --port "$port")
echo "Checking $port. Keep motor power disconnected."
info=$("${tool[@]}" flash_id) || { echo "$info" >&2; exit 1; }
echo "$info"
if ! grep -Eq 'Detected flash size: (4|8|16|32)MB' <<<"$info"; then
    echo "Expected at least 4 MB of flash. No write attempted." >&2; exit 1
fi
[[ "$mode" == flash ]] || exit 0
cd "$build_dir"
for file in flash_args lab_agitator.bin partition_table/partition-table.bin bootloader/bootloader.bin; do
    [[ -s "$file" ]] || { echo "Missing $file. Build first." >&2; exit 1; }
done
"${tool[@]}" -b 460800 --before default_reset --after hard_reset write_flash @flash_args
