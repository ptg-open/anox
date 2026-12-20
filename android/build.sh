#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}}"
ndk="${ANDROID_NDK_HOME:-$sdk/ndk/29.0.14206865}"
if [[ ! -f "$ndk/build/cmake/android.toolchain.cmake" ]]; then
    printf 'Set ANDROID_NDK_HOME to Android NDK 29.0.14206865.\n' >&2
    exit 1
fi

./prepare.sh
command -v glslangValidator >/dev/null || command -v glslang >/dev/null || {
    printf 'Install the glslang shader compiler and put it on PATH.\n' >&2
    exit 1
}

# CMake records absolute paths. Use a new cache if the checkout moved.
native=.work/native
if [[ -f "$native/CMakeCache.txt" ]]; then
    configured_source="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$native/CMakeCache.txt")"
    if [[ ! "$configured_source" -ef .work/engine ]]; then
        checkout_key="$(printf '%s' "$PWD" | shasum -a 256 | cut -c1-12)"
        native=".work/native-$checkout_key"
    fi
fi
vendor="$(cd ../vendor && pwd)"
cmake -S .work/engine -B "$native" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-30 \
    -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DNOX_BUILD_TESTS=OFF -DNOX_BUILD_VIDEOTOOLS=OFF \
    -DNOX_GAME_DIR= -DNOX_SAVE_DIR= -DNOX_MODS_LIBRARY= \
    -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
    -DFETCHCONTENT_SOURCE_DIR_SDL3="$vendor/sdl" \
    -DSDL_REVISION="SDL-release-3.4.16-0-gfa2c02bb6" \
    -DFETCHCONTENT_SOURCE_DIR_ZSTD="$vendor/zstd" \
    -DFETCHCONTENT_SOURCE_DIR_MINIZ="$vendor/miniz" \
    -DFETCHCONTENT_SOURCE_DIR_DR_MP3="$vendor/dr-libs" \
    -DFETCHCONTENT_SOURCE_DIR_BCDEC="$vendor/bcdec" \
    -DFETCHCONTENT_SOURCE_DIR_STB_IMAGE="$vendor/stb" \
    -DFETCHCONTENT_SOURCE_DIR_STB_TRUETYPE="$vendor/stb" \
    -DFETCHCONTENT_SOURCE_DIR_LUAU="$vendor/luau" \
    -DFETCHCONTENT_SOURCE_DIR_MINIUPNPC="$vendor/miniupnpc" \
    -DFETCHCONTENT_SOURCE_DIR_IMGUI_DOCKING="$vendor/imgui" \
    -DFETCHCONTENT_SOURCE_DIR_NOTO_SANS="$vendor/noto-sans" \
    -DFETCHCONTENT_SOURCE_DIR_NOTO_SANS_LICENSE="$vendor/noto-sans/license" \
    -DFETCHCONTENT_SOURCE_DIR_CAUDEX="$vendor/caudex" \
    -DFETCHCONTENT_SOURCE_DIR_CAUDEX_LICENSE="$vendor/caudex"
cmake --build "$native" --target noxsdl --parallel "${NOX_BUILD_JOBS:-2}"

package=.work/package
rm -rf "$package"
mkdir -p "$package/jniLibs/arm64-v8a" "$package/assets/engine"
cp "$native/noxsdl/libnoxcore.so" "$native/_deps/sdl3-build/libSDL3.so" \
    "$package/jniLibs/arm64-v8a/"
strip_tool="$(find "$ndk/toolchains/llvm/prebuilt" -path '*/bin/llvm-strip' -print -quit)"
"$strip_tool" --strip-unneeded "$package/jniLibs/arm64-v8a/"*.so
cp -R .work/engine/noxsdl/res/fonts .work/engine/noxsdl/res/lang "$package/assets/engine/"
cp .work/engine/LICENSE .work/engine/NOTICE.txt .work/engine/THIRD_PARTY_NOTICES.txt \
    "$native"/noxsdl/*OFL.txt "$package/assets/engine/"

export ANDROID_HOME="$sdk"
"${NOX_GRADLE:-./gradlew}" :app:assembleDebug "$@"

apk=app/build/outputs/apk/debug/app-debug.apk
entries="$(unzip -Z1 "$apk")"
if printf '%s\n' "$entries" | grep -Eiq '(^|/)(thing|gamedata|modifier|monster)\.bin$|\.(exe|vqa|bag|map|plr)$'; then
    printf 'The APK contains an unexpected game-data file.\n' >&2
    exit 1
fi
"$sdk/build-tools/36.0.0/zipalign" -c -P 16 4 "$apk"
"$sdk/build-tools/36.0.0/apksigner" verify "$apk"
shasum -a 256 "$apk"
