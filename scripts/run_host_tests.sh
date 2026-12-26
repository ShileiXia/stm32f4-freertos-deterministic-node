#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-${REPO_ROOT}/build_host}"

echo "[HOST] Configuring C11 + ASan/UBSan build in ${BUILD_DIR}"
cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Debug \
    -DBUILD_FIRMWARE=OFF \
    -DENABLE_SANITIZERS=ON

echo "[HOST] Building core library and fault-injection tests"
cmake --build "${BUILD_DIR}" -j"$(nproc 2>/dev/null || echo 4)"

echo "[HOST] Running CTest suite under ASan + UBSan"
ctest --test-dir "${BUILD_DIR}" --output-on-failure --verbose

echo "[HOST] All host sanitizer tests passed."
