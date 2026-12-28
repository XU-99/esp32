#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cli="$project_root/.tools/bin/arduino-cli"
config="$project_root/.tools/arduino-cli.json"
expected_serial='48:CA:43:A4:CA:88'
port="${1:-/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_${expected_serial}-if00}"
if [[ $# -gt 1 ]]; then
  echo "Usage: $0 [serial-port]" >&2
  exit 2
fi
if [[ ! -x "$cli" || ! -f "$project_root/firmware/build/firmware.ino.bin" ]]; then
  echo "Run ./scripts/install_arduino.sh and ./scripts/build.sh first." >&2
  exit 1
fi

# Check the USB serial even when a /dev/ttyACM path is supplied.
python3 - "$port" "$expected_serial" <<'PY'
from pathlib import Path
import sys

port = Path(sys.argv[1])
if not port.exists():
    raise SystemExit(f"Serial port not found: {port}")
device = (Path('/sys/class/tty') / port.resolve().name / 'device').resolve()
for parent in (device, *device.parents):
    serial = parent / 'serial'
    if serial.is_file():
        actual = serial.read_text().strip()
        if actual.upper() != sys.argv[2].upper():
            raise SystemExit(f"Wrong USB device: {actual}")
        break
else:
    raise SystemExit('Cannot verify USB serial; refusing to flash')
print(f"Verified target: {sys.argv[2]}")
PY

"$cli" --config-file "$config" upload \
  --fqbn 'esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB' \
  --port "$port" --input-dir "$project_root/firmware/build" "$project_root/firmware"
