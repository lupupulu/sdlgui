#!/bin/sh
# 构建 SDLGUI 控件展示页的 Android APK（默认 x86_64，模拟器用）。
# 用法：sh tools/android/build_showcase.sh [abi]
# 需要：Android SDK（ndk、build-tools、platforms）和网络（首次下载 SDL3 预编译包）。
set -eu

root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"

abi=${1:-x86_64}
api=${ANDROID_MIN_API:-21}

. tools/android/common.sh
android_init
android_ensure_deps "$root/build/android-deps"

# 内嵌字体/占位图标和 CDS 依赖是普通 make 目标，先准备好再交叉编译。
make -s prepare-cds build/pacman_pixel_font.c build/lost_icon.c
mkdir -p build/android
python3 tools/gen_android_assets.py assets \
    -o build/android/sdlgui_assets.c --symbol sdlgui_showcase_assets

cc=$(android_cc)
objdir=build/android/obj-$abi
rm -rf "$objdir"
mkdir -p "$objdir"

# shellcheck disable=SC2046
cflags="-std=c99 -O2 -g -fPIC -Wno-typedef-redefinition -D__ANDROID__=1 -DSDLGUI_NO_GETTEXT=1 \
 -Isrc -Isrc/sdlgui $(android_headers)"

for src in src/sdlgui/*.c src/CDS/cds.c build/pacman_pixel_font.c build/lost_icon.c \
    build/android/sdlgui_assets.c tests/showcase.c; do
    name=$(basename "$src" .c)
    "$cc" --target="$abi-linux-android$api" $cflags -c "$src" -o "$objdir/$name.o"
done

# shellcheck disable=SC2046
"$cc" --target="$abi-linux-android$api" -shared -o "build/android/libmain-$abi.so" \
    "$objdir"/*.o $(android_link_flags "$abi")

android_write_manifest build/android/AndroidManifest.xml \
    io.github.lupupulu.sdlgui_showcase "SDLGUI 控件展示"
android_package "$root/build/android/sdlgui-showcase-$abi.apk" sdlgui-showcase \
    io.github.lupupulu.sdlgui_showcase build/android/AndroidManifest.xml \
    assets "build/android/libmain-$abi.so" "$abi"
