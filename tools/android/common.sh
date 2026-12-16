#!/bin/sh
# SDL3 Android 手工打包公共函数（aapt2 + d8 + zipalign + apksigner，不依赖 Gradle）。
#
# 调用方在脚本里 source 本文件，然后：
#   android_init              # 找到 SDK/NDK/build-tools
#   android_ensure_deps DIR   # 下载并解压 SDL3 / SDL3_ttf / SDL3_image 的 Android 预编译包
#   android_headers           # 输出编译头文件搜索路径
#   android_link_flags ABI    # 输出链接参数（-L 和 -l）
#   android_write_manifest FILE PACKAGE LABEL [ORIENTATION]
#   android_package OUT.APK NAME PACKAGE MANIFEST ASSETS_DIR LIBMAIN.SO ABI
#
# 依赖：curl、unzip、keytool（JDK）、Android SDK（platform、build-tools、ndk）。

ANDROID_VERSION_CODE=${ANDROID_VERSION_CODE:-3}
ANDROID_VERSION_NAME=${ANDROID_VERSION_NAME:-0.0.3}
ANDROID_SDL3_VERSION=${ANDROID_SDL3_VERSION:-3.4.22}
ANDROID_SDL3_TTF_VERSION=${ANDROID_SDL3_TTF_VERSION:-3.2.2}
ANDROID_SDL3_IMAGE_VERSION=${ANDROID_SDL3_IMAGE_VERSION:-3.4.8}
ANDROID_MIN_API=${ANDROID_MIN_API:-21}
ANDROID_TARGET_SDK=${ANDROID_TARGET_SDK:-35}

android_die(){
    echo "android: $*" >&2
    exit 1
}

android_init(){
    if [ -n "${ANDROID_NDK_HOME:-}" ] && [ -d "$ANDROID_NDK_HOME" ]; then
        ANDROID_NDK=$ANDROID_NDK_HOME
    elif [ -n "${ANDROID_NDK_ROOT:-}" ] && [ -d "$ANDROID_NDK_ROOT" ]; then
        ANDROID_NDK=$ANDROID_NDK_ROOT
    fi

    if [ -z "${ANDROID_SDK:-}" ]; then
        for dir in ${ANDROID_SDK_ROOT:-} ${ANDROID_HOME:-} "$HOME/Android/Sdk" /opt/android-sdk /usr/lib/android-sdk; do
            if [ -n "$dir" ] && [ -d "$dir" ]; then
                ANDROID_SDK=$dir
                break
            fi
        done
    fi
    [ -n "${ANDROID_SDK:-}" ] && [ -d "$ANDROID_SDK" ] || android_die "找不到 Android SDK，请设置 ANDROID_SDK_ROOT"

    if [ -z "${ANDROID_NDK:-}" ]; then
        for dir in "$ANDROID_SDK"/ndk/*; do
            [ -d "$dir" ] && ANDROID_NDK=$dir
        done
    fi
    [ -n "${ANDROID_NDK:-}" ] && [ -d "$ANDROID_NDK" ] || android_die "找不到 NDK，请用 sdkmanager 安装 ndk"

    ANDROID_BUILD_TOOLS=$(ls -d "$ANDROID_SDK"/build-tools/* 2>/dev/null | sort -V | tail -n 1)
    [ -n "$ANDROID_BUILD_TOOLS" ] || android_die "找不到 build-tools"
    ANDROID_JAR=$(ls -d "$ANDROID_SDK"/platforms/android-*/android.jar 2>/dev/null | sort -V | tail -n 1)
    [ -n "$ANDROID_JAR" ] || android_die "找不到 platforms/android-*/android.jar"
    ANDROID_TC=$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64
    [ -d "$ANDROID_TC" ] || android_die "找不到 NDK 工具链：$ANDROID_TC"

    export ANDROID_SDK ANDROID_NDK ANDROID_BUILD_TOOLS ANDROID_JAR ANDROID_TC
}

android_cc(){
    echo "$ANDROID_TC/bin/clang"
}

android_download(){
    url=$1
    dest=$2
    if [ -s "$dest" ]; then
        return 0
    fi
    mkdir -p "$(dirname "$dest")"
    echo "android: 下载 $(basename "$dest")"
    curl -fL --retry 3 --max-time 900 -o "$dest.tmp" "$url" || android_die "下载失败：$url"
    mv "$dest.tmp" "$dest"
}

# 解压一个 Android 预编译包，得到 $ANDROID_DEPS/<name>/aar/prefab/...
android_unpack_aar(){
    zip=$1
    name=$2
    dest=$ANDROID_DEPS/$name
    if [ -f "$dest/.ok" ]; then
        return 0
    fi
    rm -rf "$dest"
    mkdir -p "$dest"
    unzip -q -o "$zip" -d "$dest/zip"
    aar=$(ls "$dest"/zip/*.aar 2>/dev/null | head -n 1)
    [ -n "$aar" ] || android_die "预编译包里没有 .aar：$zip"
    mkdir -p "$dest/aar"
    unzip -q -o "$aar" -d "$dest/aar"
    if [ -f "$dest/aar/classes.jar" ]; then
        cp "$dest/aar/classes.jar" "$dest/classes.jar"
    fi
    touch "$dest/.ok"
}

android_ensure_deps(){
    ANDROID_DEPS=$1
    mkdir -p "$ANDROID_DEPS"
    base=https://github.com/libsdl-org
    android_download "$base/SDL/releases/download/release-$ANDROID_SDL3_VERSION/SDL3-devel-$ANDROID_SDL3_VERSION-android.zip" \
        "$ANDROID_DEPS/SDL3-devel.zip"
    android_download "$base/SDL_ttf/releases/download/release-$ANDROID_SDL3_TTF_VERSION/SDL3_ttf-devel-$ANDROID_SDL3_TTF_VERSION-android.zip" \
        "$ANDROID_DEPS/SDL3_ttf-devel.zip"
    android_download "$base/SDL_image/releases/download/release-$ANDROID_SDL3_IMAGE_VERSION/SDL3_image-devel-$ANDROID_SDL3_IMAGE_VERSION-android.zip" \
        "$ANDROID_DEPS/SDL3_image-devel.zip"
    android_unpack_aar "$ANDROID_DEPS/SDL3-devel.zip" SDL3
    android_unpack_aar "$ANDROID_DEPS/SDL3_ttf-devel.zip" SDL3_ttf
    android_unpack_aar "$ANDROID_DEPS/SDL3_image-devel.zip" SDL3_image
    export ANDROID_DEPS
}

android_headers(){
    printf '%s\n' \
        "-I$ANDROID_DEPS/SDL3/aar/prefab/modules/SDL3-Headers/include" \
        "-I$ANDROID_DEPS/SDL3_ttf/aar/prefab/modules/SDL3_ttf-shared/include" \
        "-I$ANDROID_DEPS/SDL3_image/aar/prefab/modules/SDL3_image-shared/include"
}

android_link_flags(){
    abi=$1
    printf '%s\n' \
        "-L$ANDROID_DEPS/SDL3/aar/prefab/modules/SDL3-shared/libs/android.$abi" \
        "-L$ANDROID_DEPS/SDL3_ttf/aar/prefab/modules/SDL3_ttf-shared/libs/android.$abi" \
        "-L$ANDROID_DEPS/SDL3_image/aar/prefab/modules/SDL3_image-shared/libs/android.$abi" \
        "-lSDL3" "-lSDL3_ttf" "-lSDL3_image" "-llog" "-lm" "-ldl"
}

android_debug_keystore(){
    ks=$ANDROID_DEPS/debug.keystore
    if [ ! -f "$ks" ]; then
        keytool -genkeypair -keystore "$ks" -storepass android -alias androiddebugkey \
            -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
            -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1 ||
            android_die "生成调试签名失败"
    fi
    echo "$ks"
}

android_write_manifest(){
    file=$1
    package=$2
    label=$3
    orientation=${4:-}
    {
        cat <<EOF
<?xml version="1.0" encoding="utf-8"?>
<manifest xmlns:android="http://schemas.android.com/apk/res/android"
    package="$package"
    android:versionCode="$ANDROID_VERSION_CODE"
    android:versionName="$ANDROID_VERSION_NAME">
    <uses-sdk android:minSdkVersion="$ANDROID_MIN_API" android:targetSdkVersion="$ANDROID_TARGET_SDK" />
    <uses-feature android:glEsVersion="0x00020000" android:required="true" />
    <uses-feature android:name="android.hardware.touchscreen" android:required="false" />
    <application
        android:label="$label"
        android:allowBackup="false"
        android:debuggable="true"
        android:enableOnBackInvokedCallback="false"
        android:hardwareAccelerated="true"
        android:theme="@android:style/Theme.NoTitleBar.Fullscreen">
        <activity
            android:name="org.libsdl.app.SDLActivity"
            android:label="$label"
            android:exported="true"
            android:launchMode="singleInstance"
            android:alwaysRetainTaskState="true"
            android:preferMinimalPostProcessing="true"
EOF
        if [ -n "$orientation" ]; then
            printf '            android:screenOrientation="%s"\n' "$orientation"
        fi
        cat <<EOF
            android:configChanges="layoutDirection|locale|grammaticalGender|fontScale|fontWeightAdjustment|orientation|uiMode|screenLayout|screenSize|smallestScreenSize|keyboard|keyboardHidden|navigation">
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
            </intent-filter>
        </activity>
    </application>
</manifest>
EOF
    } > "$file"
}

# 手工打包 APK：把 libmain.so、SDL3 运行库、Java 类、assets 和清单合到一起。
android_package(){
    out=$1
    name=$2
    package=$3
    manifest=$4
    assets_dir=$5
    libmain=$6
    abi=$7

    build=$(dirname "$out")/apk-$name
    rm -rf "$build"
    mkdir -p "$build/lib/$abi" "$build/dex" "$build/base"

    cp "$libmain" "$build/lib/$abi/libmain.so"
    cp "$ANDROID_DEPS/SDL3/aar/prefab/modules/SDL3-shared/libs/android.$abi/libSDL3.so" "$build/lib/$abi/"
    cp "$ANDROID_DEPS/SDL3_ttf/aar/prefab/modules/SDL3_ttf-shared/libs/android.$abi/libSDL3_ttf.so" "$build/lib/$abi/"
    cp "$ANDROID_DEPS/SDL3_image/aar/prefab/modules/SDL3_image-shared/libs/android.$abi/libSDL3_image.so" "$build/lib/$abi/"

    "$ANDROID_BUILD_TOOLS/d8" --release --min-api "$ANDROID_MIN_API" \
        --lib "$ANDROID_JAR" --output "$build/dex" "$ANDROID_DEPS/SDL3/classes.jar" ||
        android_die "d8 失败"

    "$ANDROID_BUILD_TOOLS/aapt2" link -o "$build/base.apk" -I "$ANDROID_JAR" \
        --manifest "$manifest" -A "$assets_dir" \
        --min-sdk-version "$ANDROID_MIN_API" --target-sdk-version "$ANDROID_TARGET_SDK" \
        --version-code "$ANDROID_VERSION_CODE" --version-name "$ANDROID_VERSION_NAME" || android_die "aapt2 链接失败"

    (cd "$build" && zip -q -0 base.apk lib/"$abi"/*.so)
    (cd "$build/dex" && zip -q "$build/base.apk" classes.dex)

    ks=$(android_debug_keystore)
    "$ANDROID_BUILD_TOOLS/zipalign" -f -p 4 "$build/base.apk" "$build/aligned.apk"
    "$ANDROID_BUILD_TOOLS/apksigner" sign --ks "$ks" --ks-pass pass:android \
        --key-pass pass:android --min-sdk-version "$ANDROID_MIN_API" \
        --out "$out" "$build/aligned.apk" || android_die "签名失败"
    "$ANDROID_BUILD_TOOLS/apksigner" verify "$out" >/dev/null || android_die "APK 校验失败"
    echo "android: 生成 $out"
}
