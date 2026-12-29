#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/board_config.sh"
if [[ $# -gt 1 ]]; then
  echo "Usage: $0 [serial-port]" >&2
  exit 2
fi
expected='/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_D4:05:92:40:8E:64-if00'
port="${1:-$expected}"
python3 - "$matrix_project_root" "$port" "$expected" <<'PY'
from pathlib import Path
import gzip
import hashlib
import sys
root,port,expected=map(Path,sys.argv[1:])
if not expected.exists() or port.resolve()!=expected.resolve():
    raise SystemExit('Target must be the recorded Matrix board D4:05:92:40:8E:64.')
backup=root/'docs/flash-backups/before-diagnostics-D40592408E64.bin.gz'
checksums=backup.parent/'SHA256SUMS'
if not backup.is_file() or not checksums.is_file():
    raise SystemExit('A verified full original Flash backup is required before upload.')
expected_hash=next((line.split()[0] for line in checksums.read_text().splitlines()
                    if line.split()[-1]==backup.name),None)
if hashlib.sha256(backup.read_bytes()).hexdigest()!=expected_hash:
    raise SystemExit('Original Flash backup checksum mismatch.')
if len(gzip.decompress(backup.read_bytes()))!=0x400000:
    raise SystemExit('Original Flash backup must contain exactly 4 MiB.')
PY
cli="$matrix_project_root/.tools/bin/arduino-cli"
config="$matrix_project_root/.tools/arduino-cli.json"
if [[ ! -x "$cli" || ! -f "$matrix_project_root/firmware/build/firmware.ino.bin" ]]; then
  echo "Run install_arduino.sh and build_diagnostics.sh first." >&2
  exit 1
fi
"$cli" --config-file "$config" upload --fqbn "$matrix_fqbn" \
  --port "$port" --input-dir "$matrix_project_root/firmware/build" "$matrix_project_root/firmware"
