#!/usr/bin/env bash
set -euo pipefail
# Keep the previous command usable after the display demo became the sensor app.
exec bash "$(dirname "${BASH_SOURCE[0]}")/build.sh" "$@"
