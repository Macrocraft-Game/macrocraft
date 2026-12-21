# Cross platform Makefile: Linux, macOS and Windows (MSYS2 MinGW64 shell).
#
#   make          debug build, then runs the game
#   make build    release build, copied with its Resources into ./dist
#   make clean    removes build output (keeps the downloaded deps)
#
# Needs: a C++20 compiler, make, git, curl, and SDL2 findable by pkg-config (GLM is downloaded automatically).
#   Debian/Ubuntu: sudo apt install build-essential git curl pkg-config libsdl2-dev libx11-dev libgl1-mesa-dev
#   macOS:         xcode-select --install && brew install pkg-config sdl2
#   Windows:       MSYS2 MinGW64 shell: pacman -S make git curl mingw-w64-x86_64-{gcc,pkg-config,SDL2}

.DEFAULT_GOAL := run

# ---------------------------------------------------------------- platform
ifeq ($(OS),Windows_NT)
  PLATFORM    := windows
  EXE         := .exe
  GENIE       := ../bx/tools/bin/windows/genie.exe
  GENIE_FLAGS := --gcc=mingw-gcc
  BIN_DIR     := win64_mingw-gcc
  SHADER_ARGS := --platform windows -p s_5_0 -O 3
  SHADER_SUB  := dx11
  PLATFORM_LIBS := -lgdi32 -lpsapi -luuid -lole32 -lwinmm -limm32 -lversion -loleaut32 -lsetupapi
else
  UNAME_S := $(shell uname -s)
  UNAME_M := $(shell uname -m)
  ifeq ($(UNAME_S),Darwin)
    PLATFORM    := macos
    EXE         :=
    GENIE       := ../bx/tools/bin/darwin/genie
    ifeq ($(UNAME_M),arm64)
      GENIE_FLAGS := --gcc=osx-arm64
      BIN_DIR     := osx-arm64
    else
      GENIE_FLAGS := --gcc=osx-x64
      BIN_DIR     := osx-x64
    endif
    SHADER_ARGS := --platform osx -p metal -O 3
    SHADER_SUB  := metal
    PLATFORM_LIBS := -framework Cocoa -framework QuartzCore -framework Metal -framework IOKit \
                     -framework CoreVideo -framework CoreFoundation
  else
    PLATFORM    := linux
    EXE         :=
    GENIE       := ../bx/tools/bin/linux/genie
    GENIE_FLAGS := --gcc=linux-gcc
    PROJ_DIR    := gmake-linux
    BIN_DIR     := linux64_gcc
    SHADER_ARGS := --platform linux -p 330
    SHADER_SUB  := glsl
    PLATFORM_LIBS := -lGL -lX11 -lpthread -ldl -lrt
  endif
endif

# ---------------------------------------------------------------- paths
CXX      ?= g++
DEPS     := deps
BGFX_DIR := $(DEPS)/bgfx
BIN      := $(BGFX_DIR)/.build/$(BIN_DIR)/bin
SHADERC  := $(BIN)/shadercRelease$(EXE)
BGFX_LIBS := $(BIN)/libbgfxRelease.a $(BIN)/libbimg_decodeRelease.a $(BIN)/libbimgRelease.a $(BIN)/libbxRelease.a
DEPS_STAMP := $(DEPS)/.built
GLM_HEADER := $(DEPS)/glm/glm/glm.hpp

MODE ?= debug
ifeq ($(MODE),release)
  OPT := -O2 -DNDEBUG
else
  OPT := -O0 -g
endif

GAME := build/$(MODE)/blockgame$(EXE)
SRC  := $(shell find src -name '*.cpp')
OBJ  := $(SRC:src/%.cpp=build/$(MODE)/%.o)

CXXFLAGS := -std=c++20 $(OPT) -Wall -Isrc -Ithird_party \
            -I$(BGFX_DIR)/include -I$(DEPS)/bx/include -I$(DEPS)/bimg/include \
            -DBX_CONFIG_DEBUG=0 -I$(DEPS)/glm $(shell pkg-config --cflags sdl2)
LDLIBS   := $(BGFX_LIBS) $(shell pkg-config --libs sdl2) $(PLATFORM_LIBS)

SHADER_DIR := Resources/shaders/$(SHADER_SUB)
SHADERS    := $(SHADER_DIR)/vs_block.bin $(SHADER_DIR)/fs_block.bin

# ---------------------------------------------------------------- user targets
run: debug
	./build/debug/blockgame$(EXE)

debug:
	@$(MAKE) --no-print-directory MODE=debug compile

build:
	@$(MAKE) --no-print-directory MODE=release compile
	rm -rf dist
	mkdir -p dist
	cp build/release/blockgame$(EXE) dist/
	cp -R Resources dist/Resources
	@echo "Release build is in ./dist"

clean:
	rm -rf build dist Resources/shaders

.PHONY: run debug build clean compile shaders

# ---------------------------------------------------------------- compiling
compile: $(GAME) shaders

$(GAME): $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LDLIBS)

build/$(MODE)/%.o: src/%.cpp third_party/stb_image.h third_party/miniaudio.h $(GLM_HEADER) $(DEPS_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(OBJ:.o=.d)

# ---------------------------------------------------------------- shaders
shaders: $(SHADERS)

$(SHADER_DIR)/vs_%.bin: shaders/vs_%.sc shaders/varying.def.sc $(DEPS_STAMP)
	@mkdir -p $(SHADER_DIR)
	$(SHADERC) -f $< -o $@ --type vertex $(SHADER_ARGS) --varyingdef shaders/varying.def.sc -i $(BGFX_DIR)/src

$(SHADER_DIR)/fs_%.bin: shaders/fs_%.sc shaders/varying.def.sc $(DEPS_STAMP)
	@mkdir -p $(SHADER_DIR)
	$(SHADERC) -f $< -o $@ --type fragment $(SHADER_ARGS) --varyingdef shaders/varying.def.sc -i $(BGFX_DIR)/src

# ---------------------------------------------------------------- dependencies
# bgfx, bx and bimg must sit next to each other. Built once with bgfx's own genie projects.
$(DEPS_STAMP):
	@mkdir -p $(DEPS)
	test -d $(DEPS)/bx   || git clone --depth 1 https://github.com/bkaradzic/bx.git   $(DEPS)/bx
	test -d $(DEPS)/bimg || git clone --depth 1 https://github.com/bkaradzic/bimg.git $(DEPS)/bimg
	test -d $(DEPS)/bgfx || git clone --depth 1 https://github.com/bkaradzic/bgfx.git $(DEPS)/bgfx
	cd $(BGFX_DIR) && $(GENIE) --with-tools $(GENIE_FLAGS) gmake
	$(MAKE) -C "$$(ls -d $(BGFX_DIR)/.build/projects/gmake-* | head -n 1)" config=release64 -j4 bx bimg bimg_decode bgfx shaderc
	touch $@

# GLM is header only, so it is just cloned (no system package needed)
$(GLM_HEADER):
	@mkdir -p $(DEPS)
	git clone --depth 1 --branch 1.0.1 https://github.com/g-truc/glm.git $(DEPS)/glm

third_party/stb_image.h:
	@mkdir -p third_party
	curl -fL -o $@ https://raw.githubusercontent.com/nothings/stb/master/stb_image.h

third_party/miniaudio.h:
	@mkdir -p third_party
	curl -fL -o $@ https://raw.githubusercontent.com/mackron/miniaudio/master/miniaudio.h