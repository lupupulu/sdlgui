# Android 构建

`build_showcase.sh` 构建控件展示页的 APK。它不使用 Gradle/Android Studio：用 NDK 的
clang 交叉编译出 `libmain.so`，再调用 SDK 里的 aapt2、d8、zipalign、apksigner 打包。

```sh
make android                  # 等价于 sh tools/android/build_showcase.sh x86_64
sh tools/android/build_showcase.sh arm64-v8a
```

需要的环境变量（都可不设，脚本会找常见位置）：

| 变量 | 说明 |
| --- | --- |
| `ANDROID_SDK_ROOT` / `ANDROID_HOME` | Android SDK；默认找 `~/Android/Sdk`、`/opt/android-sdk` |
| `ANDROID_NDK_HOME` / `ANDROID_NDK_ROOT` | NDK；默认用 SDK 下 `ndk/` 里最新的版本 |
| `ABI` | `make android ABI=arm64-v8a`，默认 `x86_64` |

首次构建会下载 SDL3、SDL3_ttf、SDL3_image 的 Android 预编译包（GitHub Releases）到
`build/android-deps/`，之后离线可用。APK 用 `build/android-deps/debug.keystore`
里的调试密钥签名。

## 文件

- `common.sh`：SDK/NDK 探测、依赖下载、APK 打包函数，pacman-gui 的 Android 构建也复用它。
- `build_showcase.sh`：编译 SDLGUI 源码和展示页，生成 `build/android/sdlgui-showcase-<abi>.apk`。

## assets 与主题

APK 里的 assets 只能通过 SDL_IOFromFile 读取，而 CDS（confc）等用 fopen。构建时
`tools/gen_android_assets.py` 会把 `assets/` 的文件清单生成 C 数组，程序启动时
`prepare_assets()` 按清单解压到内部存储，随后把 `SDLGUI_THEME_PATH` 指向解压目录。
清单变化后重新构建即可，不需要手工维护。
