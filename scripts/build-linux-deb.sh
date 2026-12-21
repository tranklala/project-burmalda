#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${BUILD_DIR:-$root/build-linux}"
dist="${DIST_DIR:-$root/dist}"

cmake -S "$root" -B "$build" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    "$@"

cmake --build "$build" -j"$(nproc)"

if [[ "${GAMZA_BUILD_TESTS:-ON}" != "OFF" ]]; then
    ctest --test-dir "$build" --output-on-failure
fi

cpack --config "$build/CPackConfig.cmake" -G DEB -B "$dist"
echo "Package written to $dist"
