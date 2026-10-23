#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if [[ $# -gt 1 ]]; then
  echo "Usage: $0 [serial-port]" >&2
  exit 2
fi

port="${1:-}"
if [[ -z "$port" ]]; then
  mapfile -t ports < <(find /dev/serial/by-id -maxdepth 1 -type l \
    -name 'usb-Espressif_USB_JTAG_serial_debug_unit_*-if00' -print 2>/dev/null | sort)
  if [[ ${#ports[@]} -eq 1 ]]; then
    port="${ports[0]}"
  elif [[ ${#ports[@]} -eq 0 && -e /dev/ttyACM0 ]]; then
    port="/dev/ttyACM0"
  else
    echo "Unable to select one ESP32-C6 serial port; pass it explicitly." >&2
    printf 'Detected ports: %s\n' "${ports[*]:-(none)}" >&2
    exit 1
  fi
fi

source "$project_root/scripts/export_env.sh" >/dev/null
if [[ ! -f "$project_root/firmware/sdkconfig" ]] || \
   ! grep -q '^CONFIG_IDF_TARGET="esp32c6"$' "$project_root/firmware/sdkconfig"; then
  echo "Firmware target is not ESP32-C6. Run: idf.py -C firmware set-target esp32c6" >&2
  exit 1
fi

echo "Flashing ESP32-C6 via $port"
idf.py -C "$project_root/firmware" -p "$port" flash monitor
