# AGENTS.md

本文件根据 `src/` 下现有代码总结项目约定，供后续修改和新增文件使用。
优先保持周边代码风格；不要为了格式化而改动无关代码。

## 项目结构

- 公开头文件在 `src/`：`sdlgui.h`、`sdlgui_fwd.h`、`sdlgui_i18n.h`、`theme.h`、
  `sdlgui_common.h`、`layout.h`、`widget.h`、`input.h`、`selection.h`、`vwindow.h`。
  这些头文件会随 `make install` 安装，修改时要同步检查 README 和 API 文档。
- 内部实现文件包括 `sdlgui.c`、`sdlgui_common.c`、`layout.c`、`widget.c`、`theme.c`、
  `theme_data.c`、`input.c`、`selection.c`、`vwindow.c`、`sdlgui_i18n.c`、
  `fontlookup.c`、`sdlgui_android.c`。窗口和事件循环在 `sdlgui.c`。
- `src/sdlgui_internal.h` 定义窗口内部状态 `sdlgui_window_state_t`，不随公开头文件安装。
- `src/CDS/` 是从同级 `../CDS` 拉取的 v0.5.1 内部依赖，已被 `.gitignore` 忽略。
  CDS 只用于主题解析、配置和内部数据结构；公开头文件不包含 CDS 头文件，动态库会
  隐藏 CDS 符号。不要修改 `src/CDS/`。
- 主题资源在 `assets/`：`theme.toml` 是主题名映射，`assets/default/config.toml`
  是主配置，`dark.toml` / `light.toml` 是配色切片，图标在 `assets/default/icon/`。
- `tests/showcase.c` 是交互式展示和控件测试页；`tests/` 下还有无窗口检查和主题测试。
  `tools/` 存放字体、图标、Android、打包和文档生成脚本。
- `tools/docgen/` 是公开 API 文档生成工具，输出到 `docs/`。

## C 代码风格

- 使用 C99，4 个空格缩进，不使用 Tab。
- 函数、`if`、`for`、`while`、`switch` 的左花括号放在同一行：

  ```c
  static void package_update(void *p){
      if(card==NULL){
          return;
      }else{
          ...
      }
  }
  ```

- `else` 紧跟在右花括号后：`}else{`、`}else if(...){`。
- 控制关键字和括号之间不加空格：`if(...)`、`for(...)`、`while(...)`、`switch(...)`。
- 函数调用、参数列表、数组下标中逗号后不加空格：`ALIGN_POS(ALIGN_START,ALIGN_START,0,0)`、`layout_create(a,b,c)`。
- 二元运算符、赋值、比较、三元运算符两侧不加空格：

  ```c
  float width=parent->width*0.5f;
  if(item==NULL||width<=0.0f){
      return NULL;
  }
  ```

- 指针星号靠近类型：`layout_t *l`、`char *name`、`const char *text`。
- 强制类型转换写成 `(layout_t *)card`。
- 结构体初始化使用指定初始化器，`=` 两侧不留空格：

  ```c
  static package_t packages[]={
      {
          .name="pacman",
          .version="6.1.0",
          .installed=1
      }
  };
  ```

- 多行函数调用保持 4 空格续行，末尾 `);` 单独一行：

  ```c
  layout_list_t *list=layout_list_create(
      parent,
      0.0f,
      0.0f,
      ALIGN_POS_FREE,ALIGN_SIZE_FILL,
      0,
      (layout_t *)cards[0],
      NULL
  );
  ```

- 长条件可以在 `||` / `&&` 后换行，续行统一缩进 4 个空格。
- 空行用于分隔逻辑段落；同一函数内不要把每个语句都用空行隔开。
- 编译选项包含 `-Wall -Wextra -Wshadow`，提交前确保没有警告。

## 命名与接口

- 类型使用 `_t` 后缀：`layout_t`、`widget_selector_t`、`layout_input_t`。
- 布局构造函数使用 `layout_<控件>_create`：`layout_list_create`、
  `layout_label_create`、`layout_input_create`、`layout_rect_create`。
- 控件构造函数沿用现有前缀：
  - `widget_<控件>_create`：主题版本
  - `widget_<控件>_create_raw`：显式传入尺寸/字体/颜色的 raw 版本
  - `widget_*_set_*`：控件属性设置
- 内部辅助函数使用 `static`，命名为 `xxx_yyy`；文件内部状态也用 `_` 分隔。
- 公开函数和结构体字段要能表达用途；已有公开 API 不要随意改名。
- 公开结构体在定义处写成 `typedef struct name_t{...}name_t;`；跨头文件引用时用
  `struct name_t *` 并就近声明结构标签，不要在 `sdlgui_common.h` 集中列出前置 typedef。
- 内置类型 ID 在所属头文件分配，类型链数组定义在对应 create 函数附近，调试名由各模块的
  `layout_type_name_*` 辅助函数提供并由 `layout_type_name()` 汇总；新增类型时同步更新这些
  位置，不要恢复集中式类型宏。现有 ID 分配为：layout 1–10（`LAYOUT_INPUT` 在 `input.h`）、
  widget 0x1000–0x1014（`WIDGET_INPUT` 在 `input.h`）、input 0x1100–0x1101、
  selection 0x1102、draft 0x2000–0x2007、bbox 0x3000–0x3002。
- 公开头文件尽量不直接包含 SDL 头文件。只通过指针使用的 SDL 类型用
  `sdlgui_fwd.h` 前向声明；需要调用 SDL 函数的源文件自行包含对应 SDL 头文件
  （目前 `theme.h` 为使用 `TTF_FontStyleFlags` 包含 SDL3_ttf，`sdlgui_common.h`
  为使用 `SDL_Rect` 包含 `<SDL3/SDL_rect.h>`）。
- 控件和布局通过 `layout_base()` 访问共同字段；具体类型 ID 位于 `type[0]`，
  可用 `layout_is()` 判断基类，自定义类型从 `TYPE_USER` 开始分配。

## 主题修改说明

- 当创建或修改控件时，在主题里添加相应的部分。
- 如果一个控件存在其 `widget_<控件>_t` 的形式，则直接在切片和主配置里创建
  `[<控件>]` 表，例如 `[button]`、`[switch]`、`[checkbox]`、`[progress]`。
- 如果一个控件没有自己的 `widget_<控件>_t`，但是有其 create 函数，或不同状态时
  需要不同的大小或颜色，则在切片和主配置里创建
  `[<widget_xxx_t控件名>.<该控件控件名>]` 表，例如 `[slider.vertical]`、
  `[message_box]`、`[confirm]`。
- 当前主题配置版本是 `0.0.4`，定义在 `src/theme_data.c` 的 `theme_versions` 中。
  修改版本、字段或默认值时，同步更新 `assets/default/config.toml`、
  `dark.toml`、`light.toml`、`src/theme_data.c` 和主题测试。
- 当前 0.0.4 只接受同版本配置，缺失的颜色、尺寸和时长通过查询接口返回 0；
  内置默认主题仍需为控件提供完全可用的默认值。
- 主题图标按名字从主题的 `icon_path` 查找，无扩展名时先找 `.svg` 再找 `.png`。
  主题 TOML 文件的注释使用英文；`theme.toml` 的 `slice` 省略时跟随系统亮暗。
- 修改默认主题后运行 `make BUILD=DEBUG check`，并用 `build/sdlgui-theme`
  检查配置版本、主题位置和字体路径。

## 注释与日志

- C 代码注释使用中文，复杂逻辑用 `/* ... */` 说明原因，而不是复述代码。
- 新增代码优先使用块注释；已有 `//` 注释不强行改写。
- 主题 TOML 文件的注释使用英文。
- 用户可见字符串通过 `_()` 包裹，例如：

  ```c
  SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("Failed to create tabs"));
  ```

- 创建失败时返回 `NULL`/`0`，必要时清理已经创建的对象并记录日志。
- 公开头文件中的注释会被 `tools/docgen` 提取为 API 文档；修改公开接口时保持
  注释准确。没有源码头注释的类型、宏和函数在 `tools/docgen/notes.toml` 补充说明。

## 布局与内存约定

- 布局结构体的第一个成员是 `layout_t`（或包含 `layout_t` 的结构），以便统一挂接；
  绘制草稿和命中判定框使用 `sublayout_t` 前缀字段，不属于布局树。
- `layout_attach()` 后布局由父布局管理；删除父布局会递归删除子布局。
- `layout_create()` 传入空父布局时创建孤儿布局，挂接前不要用于绘制。
- 控件构造函数的 `parent` 为 `NULL` 时通常挂到当前窗口根布局；传入实际父布局时
  由该父布局管理。操作布局、构造纹理前先选中对应窗口。
- 明确区分“借用”和“拥有”的字符串/纹理：
  - 构造时接管所有权的字段在 `clear` 中释放。
  - 借用字符串用 `const char *` 或注释说明。
- `layout_window_t` 定义在 `layout.h`，公开字段只保留根布局、SDL 窗口/渲染器、窗口模式和
  少量跨模块标志。输入、选区、菜单、图标、子窗口等内部状态放在 `sdlgui_internal.h` 的
  `sdlgui_window_state_t` 中，只有源文件通过 `state` 访问；新增模块状态不要再加回公开结构。
- 不要覆盖外部传入控件的 callback；需要接管时先保存再转发。
- 多窗口共享主题和字体缓存，但不共享布局和纹理；窗口关闭后其布局指针在帧末失效。
  跨窗口复用界面时要在目标窗口重新构造布局和纹理。

## 构建与测试

常用命令：

```sh
make                    # 默认 RELEASE，生成静态库和主题管理工具
make BUILD=DEBUG        # 调试构建，优先使用开发目录的主题
make shared             # 动态库 build/libsdlgui.so（macOS 为 .dylib，Windows 为 .dll）
make check              # 无窗口检查：嵌入模式、窗口、主题、locale、虚拟列表和控件
make test               # 编译并运行展示页 build/showcase，需要图形会话
make docs               # 生成 docs/html 和 docs/SDLGUI.chm
make package            # 用当前源码树制作 Arch Linux 包到 build/archlinux/
```

- 每次修改不要都修改文档，当明确要求修改或合并/提交到main时再修改文档。
- 开发时为所有编译加 `BUILD=DEBUG`；只有发布前才切换到 `BUILD=RELEASE` 验证。
- 每次 `make` 都要保证没有警告和报错；修改后至少验证默认构建和 `make check`。
- `make check` 使用固定样例，不需要显示服务器；`make test` 运行交互式展示页。
- `tests/showcase.c` 是控件展示/测试页：创建新控件时加入展示页，并补充主题配置。
- `tests/theme_check.c`、`tests/window_check.c`、`tests/embedded_check.c`、
  `tests/vlist_check.c`、`tests/locale_check.*` 覆盖主题、窗口模式、嵌入渲染、
  虚拟列表和翻译目录；修改对应模块时同步补测试。
- `build/sdlgui-theme` 是主题管理工具，入口在 `src/sdlgui-theme/main.c`。
- Android 打包：`make android`（需要 Android SDK/NDK）；Arch 打包用 `make package`。
- 提交前运行 `git diff --check`。
- 生成文档的工具在 `tools/docgen/`，不要把 `docs/html` 当成手工维护文件：
  修改公开接口后运行 `make docs`，并提交更新后的 `docs/`。
