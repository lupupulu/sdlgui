# SDLGUI

SDLGUI 是从 pacman-gui 提取的 C99 界面库，提供 SDL3 布局、主题、字体、输入框和控件。历史标签 `v0.0.1` 和 `v0.0.2` 保留当时的源码布局，独立构建入口从拆分后的版本开始提供。

## 构建

需要 C99 编译器、make、Git、Python 3、pkg-config、SDL3、SDL3_ttf、SDL3_image。Linux 还需要 fontconfig，macOS 使用 CoreText。

```sh
make            # 静态库 build/libsdlgui.a
make shared     # 动态库 build/libsdlgui.so（macOS 为 .dylib，Windows 为 .dll + .dll.a）
make test       # 编译并运行控件展示页 build/showcase
make build/showcase-shared   # 链接动态库的展示页，验证 .so 可用
```

默认目标生成 `build/libsdlgui.a`，包含 CDS 和嵌入资源。动态库由同一批 `-fPIC` 对象生成，
在 Windows(MinGW) 下自动导出全部符号并生成导入库 `build/libsdlgui.dll.a`。使用时添加
`-Isrc -Isrc/sdlgui` 并链接 SDL3、SDL3_ttf、SDL3_image 和平台字体库；改用动态库时加
`-Lbuild -lsdlgui`（Linux/macOS 可用 `-Wl,-rpath,'$ORIGIN'` 从程序目录加载）。

`tests/showcase.c` 是控件展示/测试页：按钮、复选框、开关、选择器（切换主题切片）、输入框、
提示消息、滚动列表和滑块，同时用来检查主题、字体和图标是否正常。页面会按窗口宽度重排：
宽窗口分左右两栏，窄窗口（手机竖屏）单列，内容超出时可以滚动。运行需要图形会话。

窗口最小尺寸可用 `sdlgui_set_min_window_size(width,height)` 设置；Android 上窗口由系统全屏管理，
该调用不生效。

首次构建优先从同级的 `../CDS` 克隆 v0.4.1 到本仓库的 `src/CDS`，也可用 `make CDS_REPO=/path/to/CDS` 指定来源。没有同级仓库时从上游克隆。构建只在依赖副本中应用 Windows RGBA 整数补丁。

## 主题

默认示例位于 `assets/`。环境变量 `SDLGUI_THEME_PATH` 可覆盖搜索目录，Windows 用分号分隔，其他平台用冒号。入口 `theme.toml` 映射主题名，`slice` 省略时跟随系统，指定无效切片时取主题 `config.toml` 的 `default`。开启 `system_cover` 可使用系统配色。切片文件按后缀由 CDS 的 `confc_load` 读取。

## Android

Android 上没有窗口和鼠标的概念，SDLGUI 做了这些适配：

- 逻辑坐标按 dp 计算：窗口像素尺寸除以屏幕密度，字体/纹理再按密度栅格化；
- 鼠标和触摸事件在入队前把像素坐标换算成 dp，控件代码与桌面平台一致；
- 输入框获得焦点时自动弹出软键盘（SDL_StartTextInput）；
- 单指上下拖动可以滚动手指下的列表或整页，点击仍交给合成的鼠标事件；
- 系统字体从 `/system/fonts` 选择，CJK 的 `.ttc` 会挑简体中文 face；没有窗口图标。

### 构建 APK

不需要 Gradle 或 Android Studio 工程：`make android` 用 NDK 交叉编译，再用 SDK 里的
aapt2、d8、zipalign 和 apksigner 打包。

```sh
make android ABI=x86_64        # build/android/sdlgui-showcase-x86_64.apk
adb install -r build/android/sdlgui-showcase-x86_64.apk
```

需要 Android SDK（ndk、build-tools、platforms，可用 `ANDROID_SDK_ROOT`、`ANDROID_NDK_HOME`
指定）和网络：首次构建会下载 SDL3、SDL3_ttf、SDL3_image 的 Android 预编译包并缓存到
`build/android-deps/`。默认 ABI 是 `x86_64`（模拟器），真机改成 `ABI=arm64-v8a`。
更多说明见 [tools/android/README.md](tools/android/README.md)。

APK 里的 assets 不能直接用 fopen 读取：展示页启动时调用 `sdlgui_prepare_assets()`，
按 `tools/gen_android_assets.py` 生成的清单把 `assets/` 解压到应用内部存储，再设置
`SDLGUI_THEME_PATH` 和窗口图标路径。应用接入 Android 时照此处理主题资源即可。
