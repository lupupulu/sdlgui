# 生成包含默认字体、缺省图标和 CDS 的静态库。
CC ?= cc
AR ?= ar
PYTHON ?= python3
PKGCONF ?= pkg-config
CDS_TAG := v0.4.1
CDS_REPO ?= $(if $(wildcard ../CDS/.git),$(abspath ../CDS),https://github.com/lupupulu/CDS.git)
PKGS := sdl3 $(shell $(PKGCONF) --exists sdl3-ttf && echo sdl3-ttf || echo SDL3_ttf) $(shell $(PKGCONF) --exists sdl3-image && echo sdl3-image || echo SDL3_image)
ifeq ($(shell uname -s),Darwin)
CPPFLAGS += -DSDLGUI_USE_CORETEXT=1
LDLIBS += -framework CoreFoundation -framework CoreText
else
PKGS += fontconfig
endif
CPPFLAGS += -Isrc -Isrc/sdlgui $(shell $(PKGCONF) --cflags $(PKGS))
CFLAGS ?= -O2 -g
PICFLAGS ?= -fPIC
CFLAGS += -std=c99 -Wall -Wextra -Wshadow -MMD -MP $(PICFLAGS)
LDLIBS += $(shell $(PKGCONF) --libs $(PKGS)) -lm
OBJS := $(patsubst src/sdlgui/%.c,build/%.o,$(wildcard src/sdlgui/*.c)) build/cds.o build/pacman_pixel_font.o build/lost_icon.o

# 动态库：Linux/BSD 为 .so，macOS 为 .dylib，Windows(MinGW) 为 .dll + 导入库。
UNAME_S := $(shell uname -s)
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
build/%.o: src/sdlgui/%.c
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
	$(CC) $(SHARED_LDFLAGS) $(OBJS) -o $@ $(LDLIBS)

# 控件展示页：静态链接
build/showcase: tests/showcase.c build/libsdlgui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

# Android APK：手工交叉编译 + aapt2/d8/apksigner 打包（不需要 Gradle）
android:
	@sh tools/android/build_showcase.sh $(if $(ABI),$(ABI),x86_64)

# 控件展示页：链接动态库，运行时从同目录加载
build/showcase-shared: tests/showcase.c $(SHARED_LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -Lbuild -lsdlgui $(SHARED_RPATH) -o $@ $(LDLIBS)

check: build/showcase build/showcase-shared
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/showcase --check
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/showcase-shared --check

test: build/showcase
	./build/showcase

clean:
	rm -rf build

-include $(OBJS:.o=.d) build/showcase.d build/showcase-shared.d
