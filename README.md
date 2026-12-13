# SDLGUI

SDLGUI 是从 pacman-gui 提取的 C99 界面库，提供 SDL3 布局、主题、字体、输入框和控件。历史标签 `v0.0.1` 和 `v0.0.2` 保留当时的源码布局，独立构建入口从拆分后的版本开始提供。

## 构建

需要 C99 编译器、make、Git、Python 3、pkg-config、SDL3、SDL3_ttf、SDL3_image。Linux 还需要 fontconfig，macOS 使用 CoreText。

```sh
make
make test
make build/input-test
make test-input
```

默认目标生成 `build/libsdlgui.a`，包含 CDS 和嵌入资源。使用时添加 `-Isrc -Isrc/sdlgui` 并链接 SDL3、SDL3_ttf、SDL3_image 和平台字体库。输入框测试需要图形会话。

首次构建优先从同级的 `../CDS` 克隆 v0.4.1 到本仓库的 `src/CDS`，也可用 `make CDS_REPO=/path/to/CDS` 指定来源。没有同级仓库时从上游克隆。构建只在依赖副本中应用 Windows RGBA 整数补丁。

## 主题

默认示例位于 `assets/`。环境变量 `SDLGUI_THEME_PATH` 可覆盖搜索目录，Windows 用分号分隔，其他平台用冒号。入口 `theme.toml` 映射主题名，`slice` 省略时跟随系统，指定无效切片时取主题 `config.toml` 的 `default`。开启 `system_cover` 可使用系统配色。切片文件按后缀由 CDS 的 `confc_load` 读取。
