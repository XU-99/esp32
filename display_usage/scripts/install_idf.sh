#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
idf_version="${IDF_VERSION:-v6.0.2}"
idf_dir="$project_root/.tools/esp-idf"

if [[ ! -d "$idf_dir/.git" ]]; then
  git clone -b "$idf_version" --depth 1 --recursive --shallow-submodules \
    https://github.com/espressif/esp-idf.git "$idf_dir"
fi

"$idf_dir/install.sh" esp32c6
source "$idf_dir/export.sh" >/dev/null

if ! command -v cmake >/dev/null || ! command -v ninja >/dev/null; then
  python -m pip install --prefix "$project_root/.tools/host" cmake ninja
fi

echo "Run: source $project_root/scripts/export_env.sh"
