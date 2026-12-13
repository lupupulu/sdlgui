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
CFLAGS += -std=c99 -Wall -Wextra -Wshadow -MMD -MP
LDLIBS += $(shell $(PKGCONF) --libs $(PKGS)) -lm
OBJS := $(patsubst src/sdlgui/%.c,build/%.o,$(wildcard src/sdlgui/*.c)) build/cds.o build/pacman_pixel_font.o build/lost_icon.o

.PHONY: all prepare-cds test-input clean
all: build/libsdlgui.a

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

build/input-test: tests/input_test.c build/libsdlgui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

test-input: build/input-test
	./$<

clean:
	rm -rf build

-include $(OBJS:.o=.d) build/input-test.d

.PHONY: test
build/theme-test: tests/theme_test.c build/libsdlgui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $< build/libsdlgui.a -o $@ $(LDLIBS)

test: build/theme-test
	mkdir -p build/fixtures/sample
	printf 'default="sample"\nslice="dark"\n' > build/fixtures/theme.toml
	sed 's/dark.toml/dark.json/' assets/default/config.toml > build/fixtures/sample/config.toml
	cp assets/default/light.toml build/fixtures/sample/
	printf '{"color":[305420031],"text":[4294967295]}\n' > build/fixtures/sample/dark.json
	SDLGUI_THEME_PATH='build/empty:$$SDLGUI_FIXTURE' SDLGUI_FIXTURE=build/fixtures ./build/theme-test
	sed 's/dark.toml/dark.yaml/' assets/default/config.toml > build/fixtures/sample/config.toml
	printf 'color: [305420031]\ntext: [4294967295]\n' > build/fixtures/sample/dark.yaml
	SDLGUI_THEME_PATH='build/empty:$$SDLGUI_FIXTURE' SDLGUI_FIXTURE=build/fixtures ./build/theme-test

-include build/theme-test.d
