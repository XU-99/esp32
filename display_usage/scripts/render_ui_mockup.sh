#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
renderer="$project_root/firmware/build/render_ui_mockup"
output="${1:-$project_root/docs/ui-mockup-v2.png}"

cc -std=c11 -O2 -D_POSIX_C_SOURCE=200809L \
  -I"$project_root/firmware/src" \
  -I"$project_root/firmware/build/config" \
  "$project_root/scripts/render_ui_mockup.c" \
  "$project_root/firmware/src/ui.c" \
  -lz -o "$renderer"
"$renderer" "$output"
echo "$output"
