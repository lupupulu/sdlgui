# SDLGUI

SDLGUI 是一个 C99 界面库，基于 SDL3、SDL3_ttf 和 SDL3_image。

当前版本：v0.0.4

**开发中**

**注意⚠️：布局结构体、函数声明和控件字段仍可能变化，请不要随意更新版本，这可能导致您的项目无法编译；使用动态库的程序升级后也需要重新编译。**

## 功能

1. `sdlgui.h`：库入口，提供初始化与退出、窗口和渲染器、SDL 事件处理、鼠标状态、逻辑坐标尺寸转换、消息提示和 Android 资源准备。
2. `sdlgui_common.h` 提供布局与控件公共类型、对齐、事件分派、绘制草稿和命中判定框；
   具体布局、控件和虚拟窗口类型在各自头文件的结构定义处声明。
   `layout.h` 包含该公共头，提供布局挂接、动画、按钮、列表、虚拟列表、滚动页面、标签和子窗口。
   - `layout_dispatch(p,ev)` 对布局和绘制对象使用同一入口，处理成功返回 0，未处理返回 `LAYOUT_EVENT_UNHANDLED`。
   - `layout_create()` 只接收一个事件处理函数，位置和尺寸对齐参数随构造函数传入。
   - 文本对象支持拖选、双击选词、Shift 扩选、复制，以及 HTTP、HTTPS、本地 `file:///` 链接高亮和点击打开。
3. `theme.h`：加载主题配置和配色切片，按系统亮暗切换，缓存字体和图标，并提供颜色、尺寸、时长、文字颜色和字体族查询。
4. `widget.h`：主题化控件，包括按钮、单图标按钮（`widget_button_icon_create`，成功时接管图标草稿）、开关、复选框、带右侧文本的复选框、选择器、tabs、侧栏、滑块、进度条、通用行项（开关、按钮、选择器、标签页入口）、行项列表、提示消息、弹出菜单、可编辑表格和手柄光标。
   - `widget_progress_create(parent,200.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,0.6f)` 创建完成度为 60% 的横向进度条。用 `widget_progress_set_value()` 更新比例，范围为 0 到 1。主题可配置 `progress.height`、`progress.rrect`、`progress.track` 和 `progress.fill`。
   - 安装开始时调用 `widget_progress_set_busy(progress,1)`。进度达到 100% 后，进度条上的斜条纹向右循环滚动，进度回落时自动暂停。安装结束时调用 `widget_progress_set_busy(progress,0)`，保留当前进度。主题项 `progress.animation_time` 指定循环周期，默认 1400 毫秒，设为 0 可禁用动画。
   - `widget_controller_point_create()` 创建手柄光标，默认主题用双层同心圆图标，详见下方“手柄光标”。
5. `input.h`：输入框布局和输入框控件，支持文本编辑、选区、复制剪切、横向滚动、占位文字、左侧图标、清除按钮和输入法候选窗定位；`layout_input_t.edit_cursor` 控制悬停时是否自动切换编辑光标。
6. `selection.h`：输入框和普通文本共用的选择手势、选词、剪贴板复制和选区绘制。
7. `vwindow.h`：按宿主窗口的宽窄模式创建内嵌子窗口或独立窗口。
8. 内置资源：嵌入默认字体、缺省图标和 CDS。CDS 是库的内部依赖，公开头文件不包含 CDS 头文件；Linux/macOS 动态库隐藏 CDS 符号，不导出 `confc_*`、`ini_*` 等内部接口。
9. `sdlgui_app.h`：管理应用目录、配置文件和 gettext 翻译。

## 安装及使用

首先，确保电脑上有可用的 git、C99 编译器和可以连接至 [github](https://github.com) 的网络。

获取源码：

```sh
git clone https://github.com/lupupulu/sdlgui.git
cd sdlgui
```

同时拉取构建依赖 CDS（可选，首次 `make` 会自动完成）：

```sh
git clone --branch v0.5.1 https://github.com/lupupulu/CDS.git ../CDS
```

首次构建会优先从同级的 `../CDS` 克隆 v0.5.1 到本仓库的 `src/CDS`，也可用 `make CDS_REPO=/path/to/CDS` 指定来源。没有同级仓库时从上游克隆。

### 编译

需要 C99 编译器、make、Git、Python 3、SDL3、SDL3_ttf、SDL3_image。Linux 还需要 fontconfig，macOS 使用 CoreText。构建不调用 pkg-config，依赖默认放在系统头文件/库目录；安装在自定义前缀时通过 `CPPFLAGS`、`LDFLAGS` 和 `LDLIBS` 追加路径和库。

```sh
make            # 默认 RELEASE，生成静态库 build/libsdlgui.a
make BUILD=DEBUG test   # 带调试信息，默认使用项目 assets/，可用 SDLGUI_THEME_PATH 覆盖
make BUILD=RELEASE test # 使用用户和系统主题，与 make test 相同
make shared     # 动态库 build/libsdlgui.so（macOS 为 .dylib，Windows 为 .dll + .dll.a）
make check      # 无窗口测试静态和动态链接，验证控件、选区、主题切换和窗口模式
make test       # 编译并运行控件展示页 build/showcase
make BUILD=DEBUG game-test # 运行 SDL3 双挡板对战 Orbit Rally，测试内嵌界面
make build/showcase-shared   # 链接动态库的展示页，验证 .so 可用
make docs       # 生成 docs/html 参考手册和 docs/SDLGUI.chm（需要 doxygen 和 chmcmd）
make install     # 安装动态库、公开头文件和默认主题
make uninstall   # 卸载动态库、公开头文件和默认主题
make package     # 用当前源码树制作 Arch Linux 包到 build/archlinux/
```

`BUILD=DEBUG` 定义 `DEBUG` 并使用 `-g`。`BUILD=RELEASE` 定义 `RELEASE`，使用 `-O2` 并启用链接时优化，优先使用 `-flto=auto`，不支持时回退到 `-flto`，链接时加 `-s`。切换模式自动重建，输出文件名保持不变。
未显式选择用户主题时，调试构建在常规主题目录前依次搜索可执行文件相对的 `assets`、`../assets` 和 `themes`。发布构建跳过这三个目录。两种模式均可通过 `SDLGUI_THEME_PATH` 指定搜索路径。`make check` 使用仓库样例，交互式 `make test` 遵循所选模式。

`make install` 安装主题管理工具 `$(BINDIR)/sdlgui-theme`（默认在 `$(PREFIX)/bin`）、动态库（`libsdlgui.so`/`.dylib`/`.dll`）、公开头文件
（`sdlgui.h`、`sdlgui_fwd.h`、`sdlgui_app.h`、`theme.h`、`sdlgui_common.h`、`layout.h`、`widget.h`、`input.h`、`selection.h`、`vwindow.h`）和默认主题
（`theme.toml`、`default/` 配置及图标），不安装静态库和内部头文件。
头文件安装到 `$(INCLUDEDIR)/sdlgui`，默认主题安装到 `$(THEMEDIR)`（默认 `/etc/sdlgui`）。
可用 `PREFIX=/usr`、`LIBDIR=...`、`INCLUDEDIR=...`、`THEMEDIR=...` 覆盖默认位置，
打包时可用 `DESTDIR=...` 暂存。安装后可使用 `#include <sdlgui/sdlgui.h>`，并链接
`-lsdlgui` 及各依赖库。

`make package` 使用当前源码树和本地 `src/CDS`，调用 `makepkg` 生成
`build/archlinux/sdlgui-*.pkg.tar.zst`（需要 Arch Linux 的 `base-devel` 和
`makepkg`）。版本号取自 git 描述；工作区有未提交修改时会带 `.dirty` 后缀，
也可以在执行前通过 `PKGVER=...` 指定版本号。

默认目标生成 `build/libsdlgui.a`，包含 CDS 和嵌入资源。动态库由同一批 `-fPIC` 对象生成，
Linux/macOS 下 CDS 以隐藏可见性编译进动态库，不会把 `confc_*`、`ini_*` 等内部接口暴露为动态库导出符号。
在 Windows(MinGW) 下自动导出全部符号并生成导入库 `build/libsdlgui.dll.a`。使用源码时添加
`-Isrc` 并链接 SDL3、SDL3_ttf、SDL3_image 和平台字体库；改用动态库时加
`-Lbuild -lsdlgui`（Linux/macOS 可用 `-Wl,-rpath,'$ORIGIN'` 从程序目录加载）。

`tests/showcase.c` 是控件展示/测试页：按钮、复选框、消息开关、选择器（切换主题切片）、输入框、
提示消息、滚动列表、滑块和手柄光标，同时用来检查主题、字体和图标是否正常。页面会按窗口宽度重排：
宽窗口分左右两栏，窄窗口（手机竖屏）单列，内容超出时可以滚动。`make test` 运行需要图形会话。

窗口最小尺寸可用 `sdlgui_set_min_window_size(width,height)` 设置；Android 上窗口由系统全屏管理，
该调用不生效。

使用 SDL 或 SDL_ttf 函数时，请在对应源文件中显式包含 `<SDL3/SDL.h>` 或 `<SDL3_ttf/SDL_ttf.h>`。

## API 参考文档

公开头文件的参考手册已经生成并放在 [docs/html/index.html](docs/html/index.html)，另附 Windows 帮助格式
[docs/SDLGUI.chm](docs/SDLGUI.chm)。修改公开接口后运行 `make docs` 重新生成；只生成 HTML 用
`make html`，只生成 CHM 用 `make chm`。文档工具在 `tools/docgen/`，由 Doxygen 解析公开头文件，
再按“每个头文件一页”整理成 HTML；没有源码头注释的公开符号在 `tools/docgen/notes.toml` 补充说明。
生成 CHM 需要 `chmcmd`，可以通过 `CHMCMD=/path/to/chmcmd` 指定。

## 接入已有 SDL3 游戏或应用

[双挡板对战 Orbit Rally](tests/game_test.c) 使用 SDL3 绘制场景，使用 SDLGUI 叠加菜单和计分按钮。运行 `make BUILD=DEBUG game-test`，用 W/S 或上下方向键控制左侧挡板，与右侧电脑对战。球穿过中线金色区域会加速，先得 5 分获胜。按 Esc 或点击计分按钮暂停，在菜单中勾选 Faster CPU 可提高电脑挡板的移动速度。缩放窗口可检查控件与鼠标位置是否对齐。`make check` 会在双倍尺寸的隐藏窗口中模拟点击并验证游戏状态。

宿主已有 `SDL_Window` 和对应的 `SDL_Renderer` 时，在主线程调用 `sdlgui_init_embedded()`。SDLGUI 借用这两个对象，沿用宿主的视口、逻辑分辨率、垂直同步和语言环境。当前只支持一个活动的 SDLGUI 界面。

```c
#include <SDL3/SDL.h>
#include <sdlgui/sdlgui.h>

int run_ui(SDL_Window *window,SDL_Renderer *renderer){
    if(!sdlgui_init_embedded(window,renderer,NULL)){
        SDL_Log("%s",SDL_GetError());
        return 0;
    }
    widget_progress_create(NULL,200.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,0.6f);
    int running=1;
    while(running){
        SDL_Event event;
        while(SDL_PollEvent(&event)){
            if(!sdlgui_handle_event(&event)){
                running=0;
            }
            /* 宿主继续处理原始事件。 */
        }
        /* 宿主在这里绘制游戏场景，再叠加控件，每帧只提交一次。 */
        sdlgui_render_overlay();
        SDL_RenderPresent(renderer);
    }
    sdlgui_quit();
    return 1;
}
```

将原始 SDL 事件传给 `sdlgui_handle_event()`，它在副本上换算鼠标坐标。返回 0 表示请求退出，是否退出由宿主决定。事件处理和叠加绘制时应使用相同的渲染目标及视口。`sdlgui_render_overlay()` 更新布局并绘制控件，保留场景和宿主的绘制颜色、混合模式。独立应用可以继续使用会清屏并提交帧的 `sdlgui_render_frame()`。

### 分阶段初始化

需要自定义启动顺序时，可以按下表调用。各阶段成功返回 1，失败返回 0。通过 `SDL_GetError()` 获取错误，已开始初始化时调用 `sdlgui_quit()` 清理。便捷入口 `sdlgui_init_embedded()` 会在挂接后初始化失败时自行清理。

| 阶段 | 已有窗口和渲染器 | 由 SDLGUI 新建窗口 |
| --- | --- | --- |
| 视频 | 宿主已初始化，无需重复调用 | `sdlgui_init_video()` |
| 窗口与布局 | `sdlgui_attach_renderer(window,renderer)` | `sdlgui_create_window(title,width,height)` |
| 字体 | `sdlgui_init_fonts()` | `sdlgui_init_fonts()` |
| 主题 | `sdlgui_init_theme(theme)` | `sdlgui_init_theme(theme)` |
| 可选窗口图标 | 由宿主决定是否调用 | `sdlgui_set_window_icon(path)` |

主题参数为 `NULL` 时加载默认主题，空字符串只使用内置主题，也可以传入外部主题名。`sdlgui_init_theme()` 初始化内置资源并按需加载外部配置，已有的 `sdlgui_theme_init()` 仅负责加载外部配置。

请在销毁宿主窗口和渲染器之前调用 `sdlgui_quit()`。SDLGUI 会释放布局、字体、纹理及自身获取的子系统引用。宿主可继续使用原窗口和渲染器。独立应用可使用 `sdlgui_init()` 一次完成初始化。

## 多窗口与布局类型

独立应用完成初始化后，可以在主线程创建附加窗口。每个窗口有自己的根布局、渲染器、输入状态和图标缓存。主题配置由所有窗口共享。嵌入模式仍由宿主管理单个窗口。

```c
layout_window_t *previous=sdlgui_window_current();
layout_window_t *settings=sdlgui_window_create(
    "Settings",480,320,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY
);
if(settings&&sdlgui_window_set_current(settings)){
    layout_t *root=layout_root_get();
    root->name="settings";
    layout_rect_t *panel=layout_rect_create(
        root,240,120,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,0x406080FF
    );
    if(panel){
        panel->l.name="preview";
    }
    sdlgui_window_set_current(previous);
}
```

每个事件只需传给 `sdlgui_handle_event()` 一次，每帧调用一次 `sdlgui_render_frame()` 即可更新并呈现所有独立窗口。事件和绘制回调使用所属窗口的上下文。手工构造 SDL 事件时要初始化相应的联合体成员和窗口 ID。关闭主窗口时事件处理返回 0，应用退出循环后调用 `sdlgui_quit()`。

附加窗口可在回调内调用 `sdlgui_window_close(settings)` 请求关闭。帧末会释放窗口及其布局，之后不能再使用对应指针。需要长期引用时可保存 `SDL_WindowID`，使用 `sdlgui_window_find()` 查找。操作布局、构造纹理前先选中对应窗口。跨窗口复用界面时应在目标窗口重新构造布局和纹理。

控件共享从具体类型到基础布局的只读 ID 数组，以 `TYPE_END`（0）结束。例如选择器的类型链为 `{WIDGET_SELECTOR,LAYOUT_LIST,LAYOUT_DEFAULT,TYPE_END}`。用 `panel->l.type[0]` 读取具体类型，用 `layout_is(panel,LAYOUT_RECT)` 判断是否兼容指定类型，用 `layout_type_name()` 查询内置类型名。

内置类型的 ID 在所属头文件中分配，类型链数组定义在对应 create 函数附近；`layout_type_name()` 由各模块的类型名辅助函数汇总。新增类型只需要修改所属模块。

自定义类型从 `TYPE_USER` 开始分配唯一 ID。将静态数组传给 `layout_create_typed()`，基类必须与实际结构体前缀兼容。

```c
enum { PACKAGE_CARD=TYPE_USER };
static const layout_type_t package_card_type[]={PACKAGE_CARD,LAYOUT_DEFAULT,TYPE_END};
```

实例名是借用字符串，可省略，也可以在不同窗口重复。使用 `layout_find(root,"preview")` 查找首个匹配项，`layout_dump(root)` 输出布局树。两者都只遍历已创建的虚拟列表项。

窗口的首成员就是根布局，`layout_base(window)` 和 `sdlgui_window_root(window)` 返回同一地址。按钮、开关、复选框和菜单项都直接以 `layout_button_t` 开头，共用按钮的命中框和鼠标状态。用 `layout_base(button)->width` 读取宽度，用 `layout_base(button)->enable` 控制启用状态。原先的 `menu_item->button` 对应现在的 `&menu_item->l`。内部按钮回调用于驱动控件状态，应用回调仍通过控件构造函数传入。

`layout_window_t` 定义在 `layout.h`，公开字段只保留根布局、SDL 窗口/渲染器、窗口模式和少量复用标志。
输入、选区、菜单、图标和子窗口等内部运行状态不随公开头文件导出。

公共布局结构已扩展，升级时需要重新编译依赖 sdlgui 的程序和自定义控件。

## 只读文本框

`widget_textbox_t` 自动换行，内置纵向 `widget_slider_t`。支持拖选、全选、复制和滚轮滚动，右键菜单只提供复制。展示页点击“打开新窗口”即可试用。

```c
widget_textbox_t *box=widget_textbox_create(
    NULL,460,210,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,"第一段\n第二段"
);
```

父布局传 `NULL` 时挂到当前窗口根布局。创建和 `widget_textbox_set_text(box,text)` 都会复制 UTF-8 字符串，传 `NULL` 表示空文本。替换内容会清除选区并回到顶部。
`widget_textbox_text(box)` 返回借用指针，替换内容或销毁控件后失效。
`widget_textbox_selection_range(box,&start,&end)` 在有选区时返回非零，范围为字节偏移 `[start,end)`。

## 可编辑表格

`widget_table_create()` 按行列显示文本，可选横向/纵向表头、单元格编辑、增删行列和交替背景。
行列数量与下标均不含表头，下标从 0 开始；`editable` 控制数据区，两个表头分别由
`editable_horizontal_header` / `editable_vertical_header` 控制，交叉格始终只读。
增删行列要求数据区可编辑；只读横表头锁定列，只读纵表头锁定行。

```c
widget_table_t *table=widget_table_create(
    parent,320.0f,160.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
    2,2,1,1,1,1,1,0,0
);
widget_table_set_horizontal_header(table,0,"A");
widget_table_set_vertical_header(table,0,"1");
widget_table_set_cell(table,0,0,"10");
widget_table_set_cell_align(table,0,0,ALIGN_CENTER);
```

`widget_table_set_cell()` 会复制文字，`widget_table_get_cell()` 返回的字符串借用至单元格被修改、
行列增删或表格销毁。`widget_table_set_row_weight()` / `widget_table_set_column_weight()` 为固定
行列设置有限正权重，未设置的行列和表头权重为 1。`widget_table_set_cell_align()` 支持
`ALIGN_START`、`ALIGN_CENTER`、`ALIGN_END`；越界读取返回 `ALIGN_FREE`。主题可配置 `[table]` 的
`rrect`、`toolbar_height`、`caret_blink_time`，切片提供 `background`、`header`、`text`、
`border` 和 `accent`。

## 弹出菜单

`widget_menu_create()` 创建时不挂接父布局。调用 `widget_menu_enable()` 或
`widget_menu_enable_at(menu,x,y)` 后菜单挂到当前窗口根布局并显示，不传坐标时使用当前鼠标位置；
`widget_menu_disable()` 会从根布局摘下。窄布局下菜单在指定点上方水平居中、项目横排；宽布局下
以指定点为左上角、项目纵排。项目文字支持 `\icon` 图标标记。

```c
widget_menu_t *menu=widget_menu_create();
widget_menu_add_item(menu,"\\copy copy",on_copy,NULL);
widget_menu_add_item_simple(menu,"\\close close",on_close,NULL);
widget_menu_enable_at(menu,x,y);
```

`widget_menu_add_item()`、`widget_menu_add()`、`widget_menu_add_action()` 的宏形式都接受可选的
`data` 参数；`*_data` 函数和 `*_simple` 版本分别用于带用户数据、以及只有 `void (*)(void *)` 回调的
项目。`widget_menu_show()` / `hide()`、`set_position()` 控制显示位置，`clear()` 移除全部项目，
`destroy()` 释放菜单及其项目。主题可配置 `[menu]` 的 `height_per_item`、`rrect`，切片提供
`background`、`highlight`、`text`、`border` 颜色。

## 复选框文本

`widget_checkbox_text_create()` 创建左侧复选框加右侧文本的整行可选控件，整块区域都可点击切换；
文本支持 `\icon` 标记，传 `NULL` 或空串时只显示复选框。`widget_checkbox_text_set()` 程序化设置
状态但不触发回调，`widget_checkbox_text_set_text()` 替换文本（会复制，传 `NULL` 清除文字）；
回调只在用户点击切换时调用。文本与复选框的间距由主题 `checkbox_text.gap` 控制。

## 手柄光标

`widget_controller_point_t` 合并读取所有已连接手柄（Xbox/PS 均可），初始隐藏；所属窗口拥有输入焦点且出现新的手柄按键或摇杆操作时才显示并启用。左摇杆移动圆心，右摇杆上下左右映射为鼠标滚轮，确认键（Xbox A / PS Cross）让外圈高亮、内圈向中心收缩，并在圆心位置模拟鼠标左键；Xbox X / PS 方块键模拟鼠标右键。因此普通按钮、输入框和列表也能用方向摇杆操作。窗口失焦、出现鼠标/触摸操作或所有手柄都断开连接时会立即隐藏并释放模拟按键。控件本身不接收鼠标事件，建议挂到根布局使用。

```c
widget_controller_point_t *point=widget_controller_point_create(
    layout_root_get(),ALIGN_POS_CENTER,ALIGN_SIZE_FIXED
);
```

默认主题通过 `controller_outer`、`controller_inner` 两个图标绘制同心圆。`controller_point.size`、`controller_point.speed`（逻辑像素/秒）、`controller_point.scroll_speed`（滚轮单位/秒）和 `controller_point.animation_time`(ms) 在配置中设置，`controller_point.outer`、`inner`、`confirm` 在切片中设置。`point->controllable=0` 可关闭手柄输入并隐藏光标；`widget_controller_point_set_position()` 按窗口逻辑坐标设置圆心。只有窗口拥有输入焦点时才处理手柄，因此多个窗口不会同时响应手柄。将窗口的 `gamepad_disabled` 设为非 0 可禁用手柄支持，窗口中的手柄光标会隐藏并释放模拟按键。

## 展示页启动参数

```sh
./build/showcase                  # 使用默认主题
./build/showcase --theme default  # 按名称加载外部主题
./build/showcase --theme ""       # 跳过外部配置，使用内置亮色主题
./build/showcase --theme '\0'     # 同上
```

`--theme` 后省略名称也会使用内置主题。可与 `--check` 组合，参数顺序不限。

## 主题管理工具

`make BUILD=DEBUG build/sdlgui-theme` 编译主题管理工具，用于确认当前主题的配置文件位置、
是否可用，以及主题引用的字体文件和实际路径。`--theme` 与展示页一致，`--path` 等价于
设置 `SDLGUI_THEME_PATH`：

```sh
./build/sdlgui-theme
./build/sdlgui-theme --theme default --path assets
./build/sdlgui-theme --theme ""  # 检查内置主题
```

无参数时检查当前主题。主题配置版本不是当前支持的最高版本时输出警告；主题不可用或字体无法解析时返回非零。

| 命令 | 行为 |
| --- | --- |
| `sdlgui-theme --list` 或 `-l` | 按名称列出可加载的主题目录和映射别名，去重并跳过无效配置。 |
| `sdlgui-theme --set NAME` | 校验指定名称，将对应目录写入 `~/.config/sdlgui/theme.toml` 的 `default`，关闭低优先级。找不到时不修改配置。用 `--set default` 切回原始 default 目录。 |
| `sdlgui-theme --fix` 或 `-f` | 当前主题不可用或版本落后时，将工具内嵌的新版配置、亮暗切片和图标写入 `~/.config/sdlgui/default/`，并将用户索引设为低优先级。已有 default 目录和索引分别备份到同级 `.default-*.old` 和 `.default-*.toml.bak`。可用且版本最新时不写文件。 |

写入时保留索引中的其他映射、`slice` 和 `system_cover` 等设置，TOML 会重新序列化，注释与排版不保留。配置在下次加载主题时生效。`--path` 和 `SDLGUI_THEME_PATH` 只覆盖读取路径；使用它们时需将用户配置目录和选定主题所在目录都纳入搜索路径。

## 主题

调用 `widget_sidebar_set_collapsible(sidebar,0)` 可隐藏按钮并禁止手动和程序收展，窄窗口下自动收起以保留正文。传入 `1` 恢复收展。`widget_button_icon_file_create` 和 `widget_button_icon_folder_create` 共用主题的 `folder` 图标，分别打开系统文件和文件夹单选对话框。选择成功后回调收到按钮和临时 UTF-8 路径，需长期保存时请复制。展示页主窗口的普通输入框下方可选择文件，在“新窗口 → 选择路径”中可选择文件夹。

普通输入框、搜索框和文件路径输入框共用 `config.toml` 中的 `[input]` 行高 `height`，默认 40 px。未配置时依次使用 `item.height`、`button.height` 和 32 px。

`layout_input_t.edit_cursor`（由 `layout_input_set_edit_cursor()` 开关）控制鼠标进入输入框时是否自动切换为编辑（I 形）光标，默认关闭；`widget_input` 控件创建时开启。`widget_input_create_text()` 接受带 `\icon` 标记的字符串，开头的图标作为左侧图标，其余文字作为占位文字；搜索框使用 `\search` 创建。搜索、清除和复选框边框图标来自主题资源 `search`、`clear`、`checkbox`。

`widget_file_input_create` 把可编辑输入框与右侧文件选择按钮组合为一行。选中文件后自动填入路径，取消选择保留原文。用 `widget_input_get_text(field->input)` 读取当前路径，或用 `widget_input_set_text(field->input,path)` 设置初始值。

侧栏通过主题图标 `sidebar_collapse` 和 `sidebar_expand` 表示收起和展开操作。默认示例位于 `assets/`；`make install` 会把它安装到 `/etc/sdlgui`。未覆盖搜索路径时，含有 `default` 映射的 `~/.config/sdlgui/theme.toml` 优先于开发目录和常规路径。Linux 常规路径依次为 `~/.local/share/sdlgui`、`~/.config/sdlgui`、`/etc/sdlgui`、`/usr/share/sdlgui`。环境变量 `SDLGUI_THEME_PATH` 可覆盖搜索目录，Windows 用分号分隔，其他平台用冒号。每个目录的 `theme.toml` 可设置 `low-priority = true`（缺省为 `false`）。查找同名主题时先尝试普通目录，只有找不到可加载的匹配项时才使用低优先级目录的映射和资源。同级按路径顺序查找，指定名称不可用时再尝试默认主题。

入口 `theme.toml` 映射主题名，`slice` 省略时跟随系统，指定无效切片时取主题 `config.toml` 的 `default`。开启 `system_cover` 可使用系统配色。切片文件按后缀由 CDS 的 `confc_load` 读取。

设置应用名时，优先查找 `[app]` 下的应用名，再尝试传给 `sdlgui_init()` 的主题，例如 `class.picture` 对应 `[class]` 下的 `picture`。显式空串仍只用内置主题。Windows 和 Linux 下，索引顶层的 `no_decoration = true` 让 SDLGUI 绘制标题栏，内容区高度扣除标题栏。嵌入窗口保留宿主装饰。

### 内置主题和默认主题

没有加载外部主题时，SDLGUI 使用 [src/theme_data.c](src/theme_data.c) 中的内置主题。它参考 Windows 95 的银灰色控件、白色内容区、深蓝色选中项和直角边框，只有 `light` 一个切片。系统切换到深色模式时仍显示亮色，调用 `theme_select_slice("dark")` 返回 0。

随库安装的 [assets/default](assets/default) 主题参考 KDE Breeze，提供 `light` 和 `dark` 两个切片，可跟随系统切换。修改内置主题不会改写这些文件。手柄光标使用主题图标 `controller_outer` 和 `controller_inner`，默认主题为同心圆；尺寸、移动/滚动速度、动画和颜色分别读取 `controller_point.size/speed/scroll_speed/animation_time` 与切片中的 `controller_point.outer/inner/confirm`。文本确认窗口的默认和最小尺寸读取 `confirm.default_width/default_height/min_width/min_height`，消息框宽度读取 `message_box.width` 和内嵌模式的 `message_box.max_width_offset`。

### 版本和缺失字段

`theme_versions[0]` 是当前配置版本（`0.0.4`）。0.0.4 不再向下兼容旧版本配置，只接受当前版本；版本缺失或不受支持时，加载失败并保留原主题。旧版本的兼容补全逻辑仍保留在代码中，但不会用于 0.0.4。当前版本直接读取配置，缺失的控件颜色、尺寸和时长通过公开查询接口返回 0。

每个外部切片必须提供非空的 `color` 数组和文字颜色数组 `text`，元素为 `0xRRGGBBAA` 整数。数组短于所需下标时沿用最后一项。补全只处理缺失的键，显式透明色、零时长和零圆角均有效。字段格式错误会导致加载失败。

主题的 `fonts` 和 `text_size` 依次对应标题、副标题、正文和描述，数组短于所需下标时沿用最后一项；控件描述文字使用 `fonts[3]` 和 `text_size[3]`。

字体族名支持 `"sans-serif : style = Bold Italic"`，也可直接在主题的 `fonts` 数组中使用。以下三种写法共享同一缓存实例。

```c
TTF_Font *a=theme_obtain_font("sans-serif:style=Bold Italic",16);
TTF_Font *b=theme_obtain_font_ex("sans-serif",16,TTF_STYLE_BOLD|TTF_STYLE_ITALIC);
TTF_Font *c=theme_obtain_font_desc(&(font_desc_t){
    .family="sans-serif",
    .ptsize=16,
    .weight=FONT_WEIGHT_BOLD,
    .style=TTF_STYLE_ITALIC
});
```

字重为 0 时沿用名称中的字重，默认为 400。可指定 1～1000 的字重，实际匹配精度取决于平台和字体。显式样式与名称中的样式叠加，`TTF_STYLE_BOLD` 将字重至少提高到 700。优先使用真实粗体和斜体，缺少时由 SDL_ttf 模拟。下划线和删除线可使用 `Underline` 和 `Strikethrough`。传入空字体名可选择内嵌字体。字体归缓存所有，调用方不要关闭字体或修改样式。

以下兼容补全逻辑仅保留在代码中，0.0.4 不会启用。旧版控件优先使用切片中指定的颜色。缺失时按下表读取当前切片的基础色，下标从 0 开始。开启 `system_cover` 时，系统覆盖的基础色也参与补全。

| 基础色 | 缺少颜色时使用它的字段 |
| --- | --- |
| `color[0]` 主背景 | `button.normal`、`selector.track`、`progress.track` |
| `color[1]` 次要背景 | `button.highlight`、`checkbox.check`、`sidebar.hover`、`sidebar.selected_text`、`message.text` |
| `color[2]` 强调色 | `button.confirm`、`input.focus_border`、`checkbox.on`、`switch.on`、`progress.fill`、`slider.highlight`、`selector.selected`、`sidebar.selected`、`message.background` |
| `color[3]` 次强调色 | `divider`、`button.border`、`checkbox.off`、`switch.off`、`slider.normal` |

旧版尺寸先读取本控件的配置，缺失时沿下列顺序查找主题中显式设置的值。整条链都缺失时使用原控件在 `theme_data.c` 中的内置值。没有关联项的尺寸和时长直接回退到各自的内置值。

- `progress.height` → `slider.width`
- `checkbox.size` → `switch.height`
- `slider.least_height` → `button.height` → `item.height`
- `progress.rrect` → `slider.rrect` → `button.rrect`
- 开关、复选框、选择器和提示消息的 `rrect` → `button.rrect`

### 应用目录、配置和翻译

独立窗口使用 `sdlgui_init(title,width,height,iconpath,theme,app_name)`，退出时调用 `sdlgui_quit()`。分阶段初始化或无窗口程序可以直接使用 `sdlgui_app.h`。

```c
sdlgui_app_init("pacman-gui");
if(config_add("prefs.toml",1)){
    int64_t size=config_take_integer(config_find("prefs:size"));
    if(size<=0){
        config_set("prefs.toml","size","14");
    }
}
sdlgui_app_quit();
```

应用名同时用于 `SDLGUI_APP_NAME` 和 gettext 域名，传入 NULL 或空串时默认使用 `SDLGUI_TEXT_DOMAIN`。DEBUG 保留已有环境变量，RELEASE 覆盖。应用名应为单个目录名。未调用 `sdlgui_app_init()` 时，目录查询同样使用 `SDLGUI_TEXT_DOMAIN`。

`sdlgui_app_get_config/data/cache` 分别在 `~/.config`、`~/.local/share`、`~/.cache` 的应用子目录打开相对路径，读取时依次对应全局目录 `/etc`、`/usr/share`、`/var/cache`。w/a 自动创建用户目录和文件，返回的流由调用者关闭。以冒号开头的图标名按用户配置、用户数据、全局配置、全局数据顺序查找，配置目录下使用 `theme/icon`，数据目录下使用 `icon`。

`sdlgui_app_get_dir(dir,path,create)` 返回用户配置、数据或缓存目录下的绝对路径，`path` 为空时返回应用目录本身，`create` 非零时创建目标目录，编写需要目录路径的功能（构建缓存、备份或原子替换）时使用它。没有 `HOME` 的环境会回退到 SDL 用户目录。

`config_add(path,w)` 注册 TOML、JSON、YAML 或 INI 配置。路径默认相对应用配置目录，支持 `/` 开头的绝对路径和 `~/` 或 `～/` 开头的用户路径。`config_sub(path)` 解除管理，可写文件先保存，保存失败返回 0 并保留管理。w 非零时优先打开可写文件，找不到时创建用户文件，退出时重新序列化。注释和排版可能变化。查询可用 `config_find_a("prefs.toml","ui.size")` 或 `config_find("prefs:ui.size")`。省略扩展名时文件名须唯一。返回节点由配置管理器持有。用 `config_set` 设置已有表内的键，值使用 JSON 字面量，INI 仅支持字符串。

翻译目录链定义在 `sdlgui.h` 的 `SDLGUI_GETTEXT_PATH` 中，多个目录始终用 `:` 分隔，可用编译宏覆盖。调试构建优先查找相对可执行文件的 `locale`、`../locale` 和 `../Resources/locale`，再查找用户目录和全局目录。gettext 读取编译后的 `locale/<语言>/LC_MESSAGES/<应用名>.mo`。Windows 和 macOS 发布构建保留安装包中的 `locale`。目录项支持 `~` 和 `$VAR`/`${VAR}` 展开，相对路径以可执行文件所在目录为基准。初始化时依次绑定目录，直到找到当前应用和语言的翻译；选中翻译文件后不再合并其他目录中的词条，未翻译的文本显示原文。所有目录都没有翻译时绑定到列表首项。

## Android

Android 上没有窗口和鼠标的概念，SDLGUI 做了这些适配：

- 逻辑坐标按 dp 计算：窗口像素尺寸除以屏幕密度，字体/纹理再按密度栅格化；
- 鼠标和触摸事件在入队前把像素坐标换算成 dp，控件代码与桌面平台一致；
- 输入框获得焦点时自动弹出软键盘（SDL_StartTextInput）；
- 单指上下拖动可以滚动手指下的列表或整页；触摸按下时先补一次悬停状态，取消或开始滚动时释放按压，点击仍交给合成的鼠标事件；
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

## 布局事件

`layout_create` 的宽高参数后只接收一个 `layout_event_func`，再传入位置和尺寸对齐参数。
`layout_dispatch(p,ev)` 对布局和绘图对象使用同一入口。处理成功返回 0，未处理返回
`LAYOUT_EVENT_UNHANDLED`，其他返回值由处理函数定义。传入空处理函数时，普通布局仍会执行默认更新。

自定义布局在 `LAYOUT_EV_UPDATE` 中调用 `layout_update(p)` 完成对齐和动画推进。
`layout_set_animation(layout,1)` 启动或重启动画，随后更新时会收到 `LAYOUT_EV_ANIMATE`，
传 0 停止。鼠标、绘制、清理分别使用 `LAYOUT_EV_MOUSE_UPDATE`、`LAYOUT_EV_DRAW`、
`LAYOUT_EV_CLEAR`。重新挂接和侧栏紧凑模式变化会通知相应子布局 `LAYOUT_EV_PARENT_UPDATE`。

侧栏导航项可用 `widget_sidebar_item_t.layout` 指定页面，挂接成功后由侧栏管理。
页面首次挂接和切换前后台时收到 `LAYOUT_EV_SUSPEND`，用 `va_arg(args,int)` 读取状态。
1 表示挂起，整页停止绘制和接收鼠标输入，页面的 `active` 置 0。0 表示进入前台。
处理事件并返回 0 的页面自行管理 `enable`，可在后台继续更新。返回
`LAYOUT_EVENT_UNHANDLED` 时，侧栏在挂起时禁用页面，恢复时重新启用。

### 子窗口

`layout_subwindow_create()` 创建与父布局同大的覆盖层和与父布局同大的点击判定框，
创建时通过 `duration` 参数指定进入/退出动画时长（毫秒）。第一层只负责动画和判定，
子窗口本身不绘制不透明背景，只渲染第二层内容容器里的控件；打开期间父布局及其页面
继续绘制和更新，只有鼠标由子窗口独占，因此不会遮蔽下面的页面。
实际内容可通过 `layout_subwindow_get_content()` 取得并按需设置大小和对齐；更新时误挂在
第一层的子布局会移入第二层内容容器再更新。进入与退出方向由
`LAYOUT_SUBWINDOW_ENTER_FADE/LEFT/RIGHT/TOP/BOTTOM` 指定。点击内容外背景时的行为由
`layout_subwindow_dismiss_t` 设置：
`NONE` 不退出，`ALWAYS` 立即禁用该子窗口，`LAST` 仅在该子窗口是最后一层时退出。
子窗口可用 `layout_subwindow_set_dismiss()` 在运行时切换行为，用
`layout_subwindow_enable()` / `layout_subwindow_disable()` 打开和关闭，
`layout_subwindow_back()` 关闭当前窗口最后打开的一层。

### 虚拟窗口

`vwindow.h` 提供跨宽窄布局的窗口封装。`vwindow_create()` 分配 `siz` 字节（至少
`sizeof(vwindow_t)`），接受宽模式独立窗口的最小宽度/高度参数，并从 `parent` 节点找到所属窗口选择形态：窄模式在宿主根布局上挂接
并打开内嵌子窗口，宽模式创建一个新的独立窗口。宽模式使用 `title`、`flags` 和取整后的
`w/h` 尺寸；窄模式使用 `w/h`、`align_pos`、`align_size` 创建子窗口内容，并用
`enter`/`dismiss` 控制动画和背景点击行为。创建后不会切换当前窗口，先调用
`vwindow_set_current()` 或 `sdlgui_window_set_current(vwindow_window())`，再用
`vwindow_root()` 取得内容根布局。`vwindow_is_embedded()` 区分两种形态，
`vwindow_close()` 关闭当前虚拟窗口。
`vwindow_create()` 会在内容根布局最底层创建全尺寸背景并记录在 `vwindow_t.background`；
内容宽高都小于父布局时使用 `button.border` 绘制边框。`vwindow_set_force_border()` 可强制
绘制边框，或在传入 0 时恢复按尺寸判断。

`vwindow_confirm_create()` 创建带背景、可滚动文本框、取消/确认按钮和可选复选框的文本确认窗口。
第一个参数是 `parent` 节点，函数从它找到所属窗口和根布局。窄模式的内嵌子窗口从下向上滑入；
宽模式新建独立窗口，默认和最小尺寸读取主题 `[confirm]` 的
`default_width/default_height` 与 `min_width/min_height`（缺省为 480×640 和 320×240），
窗口标志使用 `SDLGUI_DEFAULT_WINDOW_FLAG`，并把新窗口的 `forced_window_mode` 设为宽模式以强制宽样式。
`checkbox` 为 `NULL` 时不创建复选框，否则使用 `widget_checkbox_text_t` 创建可点击整行的复选框和右侧标签。
复选框放在按钮行上方，避免与按钮冲突。
确认或取消按钮触发时调用 `callback(window,confirm)`（`confirm` 为 1 表示确认、0 表示取消），
随后自动关闭窗口；回调内可通过 `window->checkbox->on` 读取勾选状态、通过 `window->data`
读取用户数据。

`vwindow_message_box_create()` 提供类似 Windows 的基础消息框：显示一条可换行、可选择的
消息和取消/确认按钮，没有复选框。窗口形态、动画方向和宽模式强制宽样式与
`vwindow_confirm_create()` 相同。内嵌子窗口宽度为宿主根宽度的
`message_box.max_width_offset` 倍，独立窗口宽度为 `message_box.width` 且不可调整大小；
两种形态的高度都按消息文本自适应。触发按钮后先关闭窗口，再回调 `callback(window,confirm)`，
可通过 `window->data` 读取用户数据。

### 文本选区和链接

运行 `make test`，在列表下方试用拖选、双击选词、Shift 扩选和 Ctrl/Command + A、C。Esc 清除选区。
右键点击普通文本选区只能复制。右键点击输入框选区可剪切、复制或粘贴。右键点击输入框的选区外或空白处会移动插入点，只显示粘贴。窄窗口轻触选区也可打开对应的选区菜单。
窄窗口不绘制原来的编辑竖线，选区两端改为两条高亮竖线和 Android 风格的左右把手；竖线和把手
都可以按住拖动，越过另一端时会自动交换左右，拖动时不会触发页面的触摸滚动。
把手和竖线由挂在根布局上的独立选区控件绘制，不受父容器裁剪。

输入框和普通文本共用 `src/selection.h` 的 `selection_t`，状态可零初始化。

```c
draft_text_t *text=&label->text;
text->selectable=1;
text->url_highlight=1;
text->url_jump=1;
text->url_ctrl_jump=1;
```

四个开关默认关闭。高亮和跳转可独立启用。链接高亮只绘制下划线。仅当链接可以打开时显示手形光标，要求组合键的链接在按住 Ctrl 或 Command 前显示文本选择光标。
启用 `url_jump` 后单击可打开 HTTP、HTTPS 网页或本地 `file:///` 地址，路径中的空格用 `%20` 表示。
同时开启 `url_ctrl_jump` 时需按住 Ctrl 或 Command 单击。从直接打开的链接上按下并拖动时保持手形，不启动文字选择，也不会打开链接。
`draft_text_selection_range(text,&start,&end)` 成功时返回非零，范围为 UTF-8 字节区间 `[start,end)`。

### 窗口宽窄模式

窗口逻辑宽度达到 808 点时使用宽模式，低于该值时使用窄模式。Android 按屏幕密度换算为 dp。
应用可调用 `layout_set_wide_width(720)` 调整分界值，传入 0 恢复默认值，下一次根布局更新时生效。
`layout_window_t.forced_window_mode` 可强制指定窗口模式：`LAYOUT_WINDOW_AUTO`（默认按宽度判断）、
`LAYOUT_WINDOW_NARROW` 或 `LAYOUT_WINDOW_WIDE`。`SDLGUI_DEFAULT_WINDOW_FLAG` 是单窗口
`sdlgui_init()` 使用的默认窗口标志，`sdlgui_window_create()` 等接口可传入该值。

新建或重新挂接页面时，先用 `layout_window_mode()` 读取当前模式。模式变化时，
根布局在处理鼠标和更新布局之前，向整棵布局树广播一次 `LAYOUT_EV_WINDOW_MODE_CHANGED`。
隐藏页面、tab 内容及屏幕外的 list 项也会收到事件。未挂接的布局不会收到事件。
回调中只记录模式，在普通更新阶段重新排版或增删节点。展示页的处理方式如下。

```c
case LAYOUT_EV_WINDOW_MODE_CHANGED:
    view->wide=layout_window_mode()==LAYOUT_WINDOW_WIDE;
    return 0;
case LAYOUT_EV_UPDATE:
    showcase_layout(view);
    return 0;
```

## 兼容性

开发平台是 Arch Linux，macOS、Windows 和 Android 也已经适配，优先保证以上平台。Linux 使用 fontconfig 查找系统字体，macOS 使用 CoreText，Windows 从系统字体目录获取字体，Android 从 `/system/fonts` 选择字体。

Arch Linux 执行以下命令获取所需依赖：

```sh
sudo pacman -S base base-devel git python sdl3 sdl3_ttf sdl3_image fontconfig
```

## 许可证

采用 LGPL-3.0-or-later 许可证，具体信息在 [LICENSE](LICENSE) 中。

## 反馈与贡献

如遇到问题，请记录

- 所使用的操作系统及版本
- 使用的 C 编译器
- 遇到的具体问题（编译不通过/内存溢出/越界/崩溃等）

当然你也可以提供

- CPU 型号
- 存在问题的项目

以帮助我们改进。

问题提交到 [github 页面](https://github.com/lupupulu/sdlgui/issues)。

我们欢迎任何开发者的贡献，但请确保您的贡献满足以下要求：

- 可以使用 LGPL-3.0-or-later 许可证分发
- 满足 C99 标准
- `-Wall -Wextra -Wshadow` 无警告
- 确保 `make check` 通过
- 明确说明该修改是否会导致原有的函数声明和结构体发生改变

嵌入视频或远程桌面时，可用 `sdlgui_fit_rect()` 等比居中显示，再用 `sdlgui_rect_pixel()` 将逻辑坐标转换为源像素坐标。
