#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

cd "$project_root"
bridge_python="python3"
if [[ -x .venv/bin/python ]]; then
  bridge_python=".venv/bin/python"
fi
"$bridge_python" -m unittest discover -s bridge/tests -v
"$bridge_python" -m py_compile bridge/usage_bridge.py

if [[ ! -f .tools/esp-idf/export.sh ]]; then
  echo "ESP-IDF missing; run ./scripts/install_idf.sh" >&2
  exit 1
fi

source scripts/export_env.sh >/dev/null
idf.py -C firmware build
