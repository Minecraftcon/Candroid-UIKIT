#!/usr/bin/env bash
set -euo pipefail

NDK="${ANDROID_NDK_HOME:-$HOME/envs/android-ndk-r25c}"
SDK="${ANDROID_SDK_HOME:-$HOME/envs/android-sdk}"
API=24

TOOLCHAIN="${NDK}/toolchains/llvm/prebuilt/linux-x86_64/bin"
BUILD_TOOLS=$(ls -d "${SDK}/build-tools/"* | sort -V | tail -n1)
ANDROID_JAR=$(ls -d "${SDK}/platforms/android-"*"/android.jar" | sort -V | tail -n1)

OUT_DIR="build_apk"
rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}/lib/arm64-v8a" "${OUT_DIR}/lib/armeabi-v7a"

COMMON_FLAGS=(
    -std=c++17 -O3 -shared -fPIC -static-libstdc++
    -ffunction-sections -fdata-sections -fvisibility=hidden
    -I../../include
    main.cpp
    -landroid -lEGL -lGLESv3 -llog -ljnigraphics
    -Wl,--gc-sections -Wl,--strip-all
)

echo "[1/4] Compiling arm64-v8a & armeabi-v7a shared libraries..."
"${TOOLCHAIN}/aarch64-linux-android${API}-clang++" "${COMMON_FLAGS[@]}" \
    -o "${OUT_DIR}/lib/arm64-v8a/libatlas_cui.so"

"${TOOLCHAIN}/armv7a-linux-androideabi${API}-clang++" "${COMMON_FLAGS[@]}" \
    -o "${OUT_DIR}/lib/armeabi-v7a/libatlas_cui.so"

echo "[2/4] Packaging resources with aapt2..."
"${BUILD_TOOLS}/aapt2" link \
    --manifest AndroidManifest.xml \
    -I "${ANDROID_JAR}" \
    -o "${OUT_DIR}/unaligned.apk"

(
    cd "${OUT_DIR}"
    zip -r unaligned.apk lib/
)

echo "[3/4] Aligning APK..."
"${BUILD_TOOLS}/zipalign" -f 4 "${OUT_DIR}/unaligned.apk" "${OUT_DIR}/aligned.apk"

echo "[4/4] Signing APK..."
KEYSTORE="debug.keystore"
if [ ! -f "${KEYSTORE}" ]; then
    keytool -genkeypair -v -keystore "${KEYSTORE}" -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 \
        -storepass android -keypass android \
        -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1
fi

"${BUILD_TOOLS}/apksigner" sign \
    --ks "${KEYSTORE}" \
    --ks-pass pass:android \
    --key-pass pass:android \
    --out "${OUT_DIR}/atlas_cui.apk" \
    "${OUT_DIR}/aligned.apk"

ls -lh "${OUT_DIR}/atlas_cui.apk"
