#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cli="$project_root/.tools/bin/arduino-cli"
config="$project_root/.tools/arduino-cli.json"
if [[ $# -gt 1 ]]; then
  echo "Usage: $0 [serial-port]" >&2
  exit 2
fi
if [[ ! -x "$cli" || ! -f "$project_root/firmware/build/firmware.ino.bin" ]]; then
  echo "Run ./scripts/install_arduino.sh and ./scripts/build_demo.sh first." >&2
  exit 1
fi
port="${1:-}"
if [[ -z "$port" ]]; then
  mapfile -t ports < <(find /dev/serial/by-id -maxdepth 1 -type l \
    -name 'usb-Espressif_USB_JTAG_serial_debug_unit_*-if00' -print 2>/dev/null | sort)
  if [[ ${#ports[@]} != 1 ]]; then
    echo "Pass the ESP32-S3 serial port explicitly; found ${#ports[@]} candidates." >&2
    exit 1
  fi
  port="${ports[0]}"
fi

"$cli" --config-file "$config" upload \
  --fqbn 'esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB' \
  --port "$port" --input-dir "$project_root/firmware/build" \
  "$project_root/firmware"
