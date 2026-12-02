#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NDK_HOME="${ANDROID_NDK_HOME:-}"

if [[ -z "${NDK_HOME}" && -n "${ANDROID_HOME:-}" ]]; then
  if [[ -d "${ANDROID_HOME}/ndk/28.2.13676358" ]]; then
    NDK_HOME="${ANDROID_HOME}/ndk/28.2.13676358"
  elif [[ -d "${ANDROID_HOME}/ndk" ]]; then
    NDK_HOME="$(find "${ANDROID_HOME}/ndk" -mindepth 1 -maxdepth 1 -type d | sort -r | head -n 1)"
  fi
fi

if [[ -z "${NDK_HOME}" || ! -f "${NDK_HOME}/build/cmake/android.toolchain.cmake" ]]; then
  echo "Android NDK not found. Set ANDROID_NDK_HOME or ANDROID_HOME." >&2
  exit 1
fi

echo "[1/4] Building host config generator & running C++20 unit tests..."
cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build-host" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "${ROOT_DIR}/build-host" --target levi_generate_config shaping_test font_test config_test
ctest --test-dir "${ROOT_DIR}/build-host" --output-on-failure

echo "[2/4] Configuring Android arm64-v8a build..."
cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build-arm64-v8a" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="${NDK_HOME}/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI="arm64-v8a" \
  -DANDROID_PLATFORM="android-28" \
  -DANDROID_STL="c++_shared" \
  -DLEVI_PACKAGE_CONFIG_DIR="${ROOT_DIR}/build-host/generated-config"

echo "[3/4] Compiling native mod & packaging .levipack..."
cmake --build "${ROOT_DIR}/build-arm64-v8a" --target levi_package

PACK_PATH="${ROOT_DIR}/build-arm64-v8a/myanmar_unicode-0.1.0-arm64-v8a.levipack"
echo "[4/4] Validating ${PACK_PATH}..."
python3 "${ROOT_DIR}/scripts/validate_levipack.py" "${PACK_PATH}"
