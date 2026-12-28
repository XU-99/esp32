#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cli_version="1.5.1"
core_version="3.3.8"
cli="$project_root/.tools/bin/arduino-cli"
config="$project_root/.tools/arduino-cli.json"

if [[ "$(uname -s)" != Linux || "$(uname -m)" != x86_64 ]]; then
  echo "This installer currently supports Linux x86_64." >&2
  exit 1
fi

mkdir -p "$project_root/.tools/bin"
if [[ ! -x "$cli" ]]; then
  python3 - "$project_root" "$cli_version" <<'PY'
import io
from pathlib import Path
import sys
import tarfile
import urllib.request

root = Path(sys.argv[1])
version = sys.argv[2]
url = f"https://downloads.arduino.cc/arduino-cli/arduino-cli_{version}_Linux_64bit.tar.gz"
with urllib.request.urlopen(url, timeout=60) as response:
    archive = response.read()
with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as bundle:
    member = bundle.getmember("arduino-cli")
    with bundle.extractfile(member) as source:
        binary = root / ".tools/bin/arduino-cli"
        binary.write_bytes(source.read())
        binary.chmod(0o755)
PY
fi

python3 - "$project_root" "$config" <<'PY'
import json
from pathlib import Path
import sys

root = Path(sys.argv[1]) / ".tools"
config = {
    "board_manager": {"additional_urls": [
        "https://espressif.github.io/arduino-esp32/package_esp32_index.json"
    ]},
    "directories": {
        "data": str(root / "arduino-data"),
        "downloads": str(root / "arduino-downloads"),
        "user": str(root / "arduino-user"),
    },
    "updater": {"enable_notification": False},
}
Path(sys.argv[2]).write_text(json.dumps(config, indent=2) + "\n")
PY

"$cli" version
"$cli" --config-file "$config" core update-index
"$cli" --config-file "$config" core install "esp32:esp32@$core_version"
"$cli" --config-file "$config" lib install 'HomeSpan@2.1.8' 'NimBLE-Arduino@2.5.1'

# Installation archives are no longer needed once the toolchain is installed.
rm -rf -- "$project_root/.tools/arduino-downloads"
