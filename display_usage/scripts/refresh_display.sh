#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
device_config="$project_root/bridge/state/device.env"

if [[ -f "$device_config" ]]; then
  # shellcheck disable=SC1090
  source "$device_config"
fi

mode="${1:-}"
host_arg="${2:-}"
case "$mode" in
  partial|full) ;;
  *)
    echo "Usage: $0 <partial|full> [ESP32-IP]" >&2
    exit 2
    ;;
esac

host="${host_arg:-${CODING_BALANCE_HOST:-}}"
port="${CODING_BALANCE_PORT:-8080}"
token="${CODING_BALANCE_TOKEN:-}"

if [[ -z "$host" ]]; then
  echo "Usage: $0 <partial|full> [ESP32-IP]" >&2
  echo "Or set CODING_BALANCE_HOST in $device_config" >&2
  exit 2
fi

if [[ -z "$token" && -f "$project_root/firmware/sdkconfig" ]]; then
  token="$(sed -n 's/^CONFIG_USAGE_BRIDGE_TOKEN="\(.*\)"$/\1/p' "$project_root/firmware/sdkconfig")"
fi
if [[ -z "$token" ]]; then
  echo "Set CODING_BALANCE_TOKEN or build firmware/sdkconfig first." >&2
  exit 2
fi

curl --fail-with-body --silent --show-error \
  --connect-timeout 10 \
  --max-time 30 \
  --request POST \
  --header "Authorization: Bearer $token" \
  "http://$host:$port/refresh?mode=$mode"
