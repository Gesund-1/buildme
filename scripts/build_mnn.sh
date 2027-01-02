#!/usr/bin/env bash
set -euo pipefail

SRC="${1:?Usage: build_mnn.sh MNN_SOURCE OUTPUT_DIR}"
OUT="${2:?Usage: build_mnn.sh MNN_SOURCE OUTPUT_DIR}"
NDK="${ANDROID_NDK_HOME:-${ANDROID_NDK:-}}"

if [[ -z "$NDK" || ! -f "$NDK/build/cmake/android.toolchain.cmake" ]]; then
    echo "[ERROR] Android NDK/toolchain tidak ditemukan."
    exit 2
fi

if [[ ! -f "$SRC/CMakeLists.txt" ]]; then
    echo "[ERROR] Source MNN tidak valid: $SRC"
    exit 2
fi

rm -rf "$OUT/cmake-build" "$OUT/install" "$OUT/libs"
mkdir -p "$OUT/libs"

cmake -S "$SRC" -B "$OUT/cmake-build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=armeabi-v7a \
    -DANDROID_PLATFORM=android-21 \
    -DANDROID_STL=c++_shared \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$OUT/install" \
    -DMNN_BUILD_LLM=ON \
    -DMNN_BUILD_SHARED_LIBS=ON \
    -DMNN_SEP_BUILD=ON \
    -DMNN_BUILD_TRAIN=OFF \
    -DMNN_BUILD_DEMO=OFF \
    -DMNN_BUILD_TOOLS=OFF \
    -DMNN_LLM_BUILD_DEMO=OFF \
    -DMNN_BUILD_TEST=OFF \
    -DMNN_BUILD_OPENCV=OFF \
    -DMNN_BUILD_FOR_ANDROID_COMMAND=ON \
    -DMNN_BUILD_AUDIO=OFF \
    -DMNN_BUILD_DIFFUSION=OFF \
    -DMNN_OPENCL=OFF \
    -DMNN_VULKAN=OFF \
    -DMNN_USE_SSE=OFF \
    -DMNN_ARM82=OFF

cmake --build "$OUT/cmake-build" --parallel 2 --target MNN llm

cmake --install "$OUT/cmake-build"

find "$OUT/cmake-build" -type f \
    \( -name '*.so' -o -name '*.a' \) \
    -exec cp -f {} "$OUT/libs/" \;

echo
echo "===== LIBRARY HASIL BUILD ====="
find "$OUT/libs" -maxdepth 1 -type f -print

if ! find "$OUT/libs" -maxdepth 1 -name 'libllm.so' -print -quit | grep -q .; then
    echo "[ERROR] libllm.so tidak ditemukan."
    exit 3
fi

echo "[OK] Library LLM ARM32 berhasil ditemukan."
