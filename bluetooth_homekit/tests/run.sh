#!/usr/bin/env bash
set -euo pipefail

test_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT

"${CXX:-g++}" -std=c++11 -Wall -Wextra -Wpedantic -Werror \
  "$test_dir/test_bthome.cpp" "$test_dir/../firmware/src/protocol/bthome.cpp" \
  -o "$build_dir/test_bthome"
"$build_dir/test_bthome"
"${CXX:-g++}" -std=c++11 -Wall -Wextra -Wpedantic -Werror \
  "$test_dir/test_freshness.cpp" -o "$build_dir/test_freshness"
"$build_dir/test_freshness"
