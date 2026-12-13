# Build do Bad Time Simulator: Wii U Edition (devkitPro / wut).
# Gera bts.rpx e bts.wuhb. Precisa de: devkitPPC, wut, wiiu-sdl2, wiiu-sdl2_image, wiiu-sdl2_mixer, pkg-config.

ifeq ($(strip $(DEVKITPRO)),)
$(error "DEVKITPRO nao esta definido (use a imagem devkitpro/devkitppc)")
endif
ifeq ($(strip $(DEVKITPPC)),)
$(error "DEVKITPPC nao esta definido")
endif

include $(DEVKITPRO)/wut/share/wut_rules

TARGET     := bts
BUILD      := build
ROMFS      := romfs
APP_NAME   := Bad Time Simulator
APP_SHORT  := Bad Time
APP_AUTHOR := Wii U Edition (fan project)

empty :=
space := $(empty) $(empty)
PORTLIBS_DIR := $(DEVKITPRO)/portlibs/wiiu $(DEVKITPRO)/portlibs/ppc
PKGPATH      := $(foreach d,$(PORTLIBS_DIR),$(d)/lib/pkgconfig)
PKGCONF      := PKG_CONFIG_LIBDIR=$(subst $(space),:,$(strip $(PKGPATH))) pkg-config
SDL_CFLAGS   := $(shell $(PKGCONF) --cflags sdl2 SDL2_image SDL2_mixer)
SDL_LIBS     := $(shell $(PKGCONF) --static --libs sdl2 SDL2_image SDL2_mixer)

SRCS := src/main.cpp src/core/battle.cpp src/core/timeline.cpp src/core/game.cpp
OBJS := $(patsubst src/%.cpp,$(BUILD)/%.o,$(SRCS))

CXXFLAGS := -g -O2 -Wall -std=gnu++17 -ffunction-sections $(MACHDEP) -D__WIIU__ -D__WUT__ \
            -I$(DEVKITPRO)/wut/include -Isrc/core $(SDL_CFLAGS)
LDFLAGS  := -g $(MACHDEP) $(RPXSPECS) -L$(DEVKITPRO)/wut/lib
ROMFS_LIB := $(firstword $(wildcard $(DEVKITPRO)/wut/lib/libromfs-wiiu.a $(DEVKITPRO)/portlibs/wiiu/lib/libromfs-wiiu.a))
ifneq ($(ROMFS_LIB),)
CXXFLAGS += -DHAVE_ROMFS
LIBS_ROMFS := -lromfs-wiiu
endif
LIBS     := $(SDL_LIBS) $(LIBS_ROMFS) -lwut

.PHONY: all clean
all: $(TARGET).wuhb

$(BUILD)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS)
	$(CXX) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

$(TARGET).rpx: $(TARGET).elf
	elf2rpl $< $@

$(TARGET).wuhb: $(TARGET).rpx
	wuhbtool $< $@ --content=$(ROMFS) --name="$(APP_NAME)" --short-name="$(APP_SHORT)" --author="$(APP_AUTHOR)" --icon=assets/icon.png

clean:
	rm -rf $(BUILD) $(TARGET).elf $(TARGET).rpx $(TARGET).wuhb
