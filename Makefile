# 生成包含默认字体、缺省图标和 CDS 的静态库。
CC ?= cc
AR ?= ar
PYTHON ?= python3
CDS_TAG := v0.4.1
CDS_REPO ?= $(if $(wildcard ../CDS/.git),$(abspath ../CDS),https://github.com/lupupulu/CDS.git)
UNAME_S := $(shell uname -s)

# 不依赖 pkg-config：只链接运行所需的库，默认从系统头文件/库目录查找。
# 安装在自定义前缀时，通过 CPPFLAGS 和 LDFLAGS/LDLIBS 追加 -I/-L 等参数。
ifeq ($(OS),Windows_NT)
PLATFORM_CPPFLAGS :=
PLATFORM_LDLIBS :=
else ifeq ($(UNAME_S),Darwin)
PLATFORM_CPPFLAGS := -DSDLGUI_USE_CORETEXT=1
PLATFORM_LDLIBS := -framework CoreFoundation -framework CoreText
else
PLATFORM_CPPFLAGS :=
PLATFORM_LDLIBS := -lfontconfig
endif
CPPFLAGS += -Isrc $(PLATFORM_CPPFLAGS)
CFLAGS ?= -O2 -g
PICFLAGS ?= -fPIC
CFLAGS += -std=c99 -Wall -Wextra -Wshadow -MMD -MP $(PICFLAGS)
LDLIBS += -lSDL3_ttf -lSDL3_image -lSDL3 $(PLATFORM_LDLIBS) -lm
OBJS := $(patsubst src/%.c,build/%.o,$(wildcard src/*.c)) build/cds.o build/pacman_pixel_font.o build/lost_icon.o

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

.PHONY: all shared prepare-cds test check clean android
all: build/libsdlgui.a
shared: $(SHARED_LIB)

prepare-cds:
	@sh tools/prepare_cds.sh src/CDS "$(CDS_REPO)" "$(CDS_TAG)"

src/CDS/cds.c: | prepare-cds
src/CDS/%.h: | prepare-cds

build:
	mkdir -p $@

$(OBJS): | build prepare-cds
build/%.o: src/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/cds.o: src/CDS/cds.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/pacman_pixel_font.c: assets/PacmanPixel-ASCII.ttf tools/ttf_to_c.py | build
	$(PYTHON) tools/ttf_to_c.py $< -o $@ --symbol pacman_pixel_ttf

build/lost_icon.c: tools/gen_lost_icon.py | build
	$(PYTHON) $< -o $@

build/%.o: build/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/libsdlgui.a: $(OBJS)
	$(AR) rcs $@ $^

$(SHARED_LIB): $(OBJS)
	$(CC) $(LDFLAGS) $(SHARED_LDFLAGS) $(OBJS) -o $@ $(LDLIBS)

# 控件展示页：静态链接
build/showcase: tests/showcase.c build/libsdlgui.a
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

# Android APK：手工交叉编译 + aapt2/d8/apksigner 打包（不需要 Gradle）
android:
	@sh tools/android/build_showcase.sh $(if $(ABI),$(ABI),x86_64)

# 控件展示页：链接动态库，运行时从同目录加载
build/showcase-shared: tests/showcase.c $(SHARED_LIB)
	$(CC) $(LDFLAGS) $(CPPFLAGS) $(CFLAGS) $< -Lbuild -lsdlgui $(SHARED_RPATH) -o $@ $(LDLIBS)

check: build/showcase build/showcase-shared
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/showcase --check
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/showcase-shared --check

test: build/showcase
	./build/showcase

clean:
	rm -rf build

-include $(OBJS:.o=.d) build/showcase.d build/showcase-shared.d
