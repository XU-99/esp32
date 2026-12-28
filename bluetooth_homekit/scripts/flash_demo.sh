#!/usr/bin/env bash
set -euo pipefail
# Compatibility entry for the previous flashing command.
exec bash "$(dirname "${BASH_SOURCE[0]}")/flash.sh" "$@"
