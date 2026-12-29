#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
flags=(-std=c++20 -Wall -Wextra -Werror -pedantic)
g++ "${flags[@]}" firmware/src/imu/attitude.cpp tests/test_fusion.cpp -o build/tests/fusion
g++ "${flags[@]}" firmware/src/matrix/indicators.cpp tests/test_indicators.cpp -o build/tests/indicators
g++ "${flags[@]}" tests/test_grip.cpp -o build/tests/grip
build/tests/fusion
build/tests/indicators
build/tests/grip
python3 -B -m unittest discover -s tests -v
