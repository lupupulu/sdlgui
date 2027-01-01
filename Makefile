# 生成包含默认字体、缺省图标和 CDS 的静态库。
CC ?= cc
AR ?= ar
PYTHON ?= python3
DOXYGEN ?= doxygen
CHMCMD ?= $(or $(shell command -v chmcmd),$(wildcard .t/chmtool/usr/bin/chmcmd),$(wildcard ../CDS/.t/chmtool/usr/bin/chmcmd),chmcmd)
INSTALL ?= install
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include
THEMEDIR ?= /etc/sdlgui
DESTDIR ?=
CDS_TAG := v0.5.1
CDS_REPO ?= $(if $(wildcard ../CDS/.git),$(abspath ../CDS),https://github.com/lupupulu/CDS.git)
UNAME_S := $(shell uname -s)
DOCGEN := tools/docgen/gen_docs.py
DOXYFILE := tools/docgen/Doxyfile
NOTES := tools/docgen/notes.toml
DOCS_STAMP := docs/.docs.stamp
DOCS_CHM := docs/SDLGUI.chm
DOC_HEADERS = $(addprefix src/,$(HEADERS))

# 不依赖 pkg-config：只链接运行所需的库，默认从系统头文件/库目录查找。
# 安装在自定义前缀时，通过 CPPFLAGS 和 LDFLAGS/LDLIBS 追加 -I/-L 等参数。
# CDS 只作为库的内部实现；编译 cds.o 时隐藏符号，避免 confc_*、da_* 等接口被导出。
ifeq ($(OS),Windows_NT)
PLATFORM_CPPFLAGS :=
PLATFORM_LDLIBS :=
CDS_CFLAGS :=
else ifeq ($(UNAME_S),Darwin)
PLATFORM_CPPFLAGS := -DSDLGUI_USE_CORETEXT=1
PLATFORM_LDLIBS := -framework CoreFoundation -framework CoreText
CDS_CFLAGS := -fvisibility=hidden
else
PLATFORM_CPPFLAGS :=
PLATFORM_LDLIBS := -lfontconfig
CDS_CFLAGS := -fvisibility=hidden
endif
CPPFLAGS += -Isrc $(PLATFORM_CPPFLAGS)
BUILD ?= RELEASE
ifneq ($(filter DEBUG debug,$(BUILD)),)
MODE := DEBUG
CFLAGS += -g
else ifneq ($(filter RELEASE release,$(BUILD)),)
MODE := RELEASE
# GCC 自动并行执行 LTRANS，其他编译器保留其支持的 LTO 选项。
LTO_FLAG := $(shell $(CC) -flto=auto -x c -c -o /dev/null /dev/null 2>/dev/null && echo -flto=auto || echo -flto)
CFLAGS += -O2 $(LTO_FLAG)
LDFLAGS += -s -O2 $(LTO_FLAG)
else
$(error BUILD must be DEBUG or RELEASE)
endif
CPPFLAGS += -D$(MODE)
PICFLAGS ?= -fPIC
CFLAGS += -std=c99 -Wall -Wextra -Wshadow -MMD -MP $(PICFLAGS)
LDLIBS += -lSDL3_ttf -lSDL3_image -lSDL3 $(PLATFORM_LDLIBS) -lm
OBJS := $(patsubst src/%.c,build/%.o,$(wildcard src/*.c)) build/cds.o build/pacman_pixel_font.o build/lost_icon.o
# 只安装公开 API 头文件；内部头文件不随库分发。
HEADERS := sdlgui.h sdlgui_fwd.h sdlgui_app.h theme.h sdlgui_common.h layout.h widget.h widget_html.h input.h selection.h vwindow.h
# 默认主题：theme.toml 映射、切片配置和图标。
THEME_FILES := $(patsubst assets/%,%,$(wildcard assets/theme.toml assets/default/*.toml assets/default/icon/*))

# 动态库：Linux/BSD 为 .so，macOS 为 .dylib，Windows(MinGW) 为 .dll + 导入库。
ifeq ($(OS),Windows_NT)
SHARED_LIB := build/libsdlgui.dll
SHARED_LDFLAGS := -shared -Wl,--export-all-symbols -Wl,--out-implib,build/libsdlgui.dll.a
SHARED_RPATH :=
else ifeq ($(UNAME_S),Darwin)
SHARED_LIB := build/libsdlgui.dylib
SHARED_LDFLAGS := -dynamiclib
SHARED_RPATH := -Wl,-rpath,@loader_path
else
SHARED_LIB := build/libsdlgui.so
SHARED_LDFLAGS := -shared
SHARED_RPATH := -Wl,-rpath,'$$ORIGIN'
endif

.PHONY: all shared prepare-cds test game-test check clean android install uninstall package archlinux docs html chm
all: build/libsdlgui.a build/sdlgui-theme
shared: $(SHARED_LIB)

prepare-cds:
	@sh tools/prepare_cds.sh src/CDS "$(CDS_REPO)" "$(CDS_TAG)"

src/CDS/cds.c: | prepare-cds
src/CDS/%.h: | prepare-cds

build:
	mkdir -p $@

# 切换模式时更新标记，同一模式下保留增量构建。
.PHONY: FORCE
build/.mode: FORCE | build
	@printf '%s\n' '$(MODE)' > $@.tmp
	@if cmp -s $@.tmp $@; then $(RM) $@.tmp; else mv $@.tmp $@; fi

$(OBJS): build/.mode
$(OBJS): | build prepare-cds
build/%.o: src/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

# 静态链接时允许应用自行提供新版 markuplang 的实现。
build/cds.o build/widget_html.o: CPPFLAGS += -Dhtml_load=sdlgui_html_load -Dhtml_load_from=sdlgui_html_load_from -Dhtml_unload=sdlgui_html_unload
build/cds.o: src/CDS/cds.c Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CDS_CFLAGS) -c $< -o $@

build/pacman_pixel_font.c: assets/PacmanPixel-ASCII.ttf tools/ttf_to_c.py | build
	$(PYTHON) tools/ttf_to_c.py $< -o $@ --symbol pacman_pixel_ttf

build/lost_icon.c: tools/gen_lost_icon.py | build
	$(PYTHON) $< -o $@

build/%.o: build/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/libsdlgui.a: $(OBJS)
	$(RM) $@
	$(AR) rcs $@ $^

$(SHARED_LIB): $(OBJS)
	$(CC) $(LDFLAGS) $(SHARED_LDFLAGS) $(OBJS) -o $@ $(LDLIBS)

# 控件展示页：静态链接
build/showcase: tests/showcase.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

# Android APK：手工交叉编译 + aapt2/d8/apksigner 打包（不需要 Gradle）
android:
	@sh tools/android/build_showcase.sh $(if $(ABI),$(ABI),x86_64)

# Arch Linux 包：用当前源码树和本地 CDS 生成，输出到 build/archlinux/
package: prepare-cds
	@PYTHON="$(PYTHON)" PKGVER="$(PKGVER)" sh tools/arch/build_package.sh "$(CDS_TAG)"
archlinux: package

# 控件展示页：链接动态库，运行时从同目录加载
build/showcase-shared: tests/showcase.c $(SHARED_LIB)
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< -Lbuild -lsdlgui $(SHARED_RPATH) -o $@ $(LDLIBS)

install: $(SHARED_LIB) build/sdlgui-theme
	$(INSTALL) -d $(DESTDIR)$(BINDIR)
	$(INSTALL) -m 755 build/sdlgui-theme $(DESTDIR)$(BINDIR)/
	$(INSTALL) -d $(DESTDIR)$(LIBDIR)
	$(INSTALL) -m 755 $(SHARED_LIB) $(DESTDIR)$(LIBDIR)/
	$(INSTALL) -d $(DESTDIR)$(INCLUDEDIR)/sdlgui
	for h in $(HEADERS); do \
		$(INSTALL) -m 644 src/$$h $(DESTDIR)$(INCLUDEDIR)/sdlgui/ || exit 1; \
	done
	$(INSTALL) -d $(DESTDIR)$(THEMEDIR)/default/icon
	for f in $(THEME_FILES); do \
		$(INSTALL) -m 644 assets/$$f $(DESTDIR)$(THEMEDIR)/$$f || exit 1; \
	done

uninstall:
	$(RM) $(DESTDIR)$(BINDIR)/sdlgui-theme
	$(RM) $(DESTDIR)$(LIBDIR)/$(notdir $(SHARED_LIB))
	for h in $(HEADERS); do \
		$(RM) $(DESTDIR)$(INCLUDEDIR)/sdlgui/$$h; \
	done
	for f in $(THEME_FILES); do \
		$(RM) $(DESTDIR)$(THEMEDIR)/$$f; \
	done
	-rmdir $(DESTDIR)$(INCLUDEDIR)/sdlgui 2>/dev/null
	-rmdir $(DESTDIR)$(THEMEDIR)/default/icon $(DESTDIR)$(THEMEDIR)/default $(DESTDIR)$(THEMEDIR) 2>/dev/null

# 用独立翻译域和测试目录，不读写系统中已安装的应用翻译。
build/locale-check: tests/locale_check.c src/sdlgui_app.c build/cds.o build/.mode
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) -MF build/app-locale-check.d -USDLGUI_GETTEXT_PATH \
		-DSDLGUI_GETTEXT_PATH='"global:$${SDLGUI_APP_NAME}/locale:locale:../locale:../Resources/locale"' \
		$< src/sdlgui_app.c build/cds.o -o $@ $(LDLIBS)

build/locale-default-check: tests/locale_check.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

build/app-check: tests/app_check.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

build/theme-check: tests/theme_check.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

# 默认主题只编入命令行工具，库不携带额外的资源副本。
build/default_theme.h: tools/embed_theme.py assets/theme.toml $(addprefix assets/,$(filter default/%,$(THEME_FILES))) | build
	$(PYTHON) $< $@ assets/theme.toml $(filter assets/default/%,$^)

build/sdlgui-theme: src/sdlgui-theme/main.c build/default_theme.h build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) -Ibuild $< build/libsdlgui.a -o $@ $(LDLIBS)

# 公开头文件参考手册：Doxygen 只产出 XML，页面由 gen_docs.py 生成。
html: $(DOCS_STAMP)
docs: html chm
chm: $(DOCS_CHM)

$(DOCS_STAMP): $(DOC_HEADERS) $(DOCGEN) $(NOTES) $(DOXYFILE) Makefile | build
	"$(DOXYGEN)" $(DOXYFILE)
	"$(PYTHON)" "$(DOCGEN)" --xml build/docgen/xml --out docs --notes $(NOTES) $(DOC_HEADERS)
	@touch $@

# 在切换到 docs 前解析编译器路径，支持相对路径和含空格的安装目录。
$(DOCS_CHM): $(DOCS_STAMP)
	"$(PYTHON)" -c "import os,shutil,subprocess,sys; tool=shutil.which(sys.argv[1]); tool or sys.exit('chmcmd not found: '+sys.argv[1]); subprocess.run([os.path.abspath(tool),'--no-html-scan','sdlgui.hhp'],cwd='docs',check=True); sys.exit(0 if os.path.getsize(sys.argv[2]) else 1)" "$(CHMCMD)" "$(DOCS_CHM)"

build/game-test: tests/game_test.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

game-test: build/game-test
	./build/game-test

build/embedded-check: tests/embedded_check.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

build/vlist-check: tests/vlist_check.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

build/window-check: tests/window_check.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

# 自动检查使用固定样例，交互展示页遵循构建模式。
check: export SDLGUI_THEME_PATH := $(CURDIR)/assets
check: build/locale-default-check build/app-check build/window-check build/showcase build/showcase-shared build/locale-check build/theme-check build/sdlgui-theme build/embedded-check build/vlist-check build/game-test
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/embedded-check
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/game-test --check
	HOME="$(CURDIR)/build/window-home" SDLGUI_APP_NAME=sdlgui-window-test SDLGUI_TEST_APP_HOME=1 SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/window-check
	./build/theme-check
	$(PYTHON) tests/theme_cli_check.py
	sh tests/locale_check.sh $(MODE)
	./build/vlist-check
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/showcase --check
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/showcase --theme "" --check
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/showcase-shared --check

ifeq ($(MODE),DEBUG)
# 展示页默认验证项目主题，仍允许调用方指定其他主题目录。
test: export SDLGUI_THEME_PATH ?= $(CURDIR)/assets
endif
test: build/showcase
	./build/showcase

clean:
	rm -rf build docs

-include build/locale-default-check.d build/app-check.d $(OBJS:.o=.d) build/showcase.d build/showcase-shared.d build/app-locale-check.d build/theme-check.d build/sdlgui-theme.d build/game-test.d build/embedded-check.d build/vlist-check.d build/window-check.d
