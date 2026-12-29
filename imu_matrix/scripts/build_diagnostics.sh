#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/board_config.sh"
cli="$matrix_project_root/.tools/bin/arduino-cli"
config="$matrix_project_root/.tools/arduino-cli.json"
if [[ ! -x "$cli" || ! -f "$config" ]]; then
  echo "Run bash scripts/install_arduino.sh first." >&2
  exit 1
fi
python3 "$matrix_project_root/scripts/limits.py"
"$cli" --config-file "$config" compile \
  --fqbn "$matrix_fqbn" \
  --build-path "$matrix_project_root/firmware/build" \
  --export-binaries "$matrix_project_root/firmware"
