#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cli="$project_root/.tools/bin/arduino-cli"
config="$project_root/.tools/arduino-cli.json"
if [[ ! -x "$cli" || ! -f "$config" ]]; then
  echo "Run ./scripts/install_arduino.sh first." >&2
  exit 1
fi

python3 "$project_root/scripts/generate_demo_image.py"
"$cli" --config-file "$config" compile \
  --fqbn 'esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB' \
  --build-path "$project_root/firmware/build" \
  --export-binaries \
  "$project_root/firmware"
