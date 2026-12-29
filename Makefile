DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
PORTLIBS  := $(DEVKITPRO)/portlibs/3ds
LIBCTRU   := $(DEVKITPRO)/libctru

PREFIX  := $(DEVKITARM)/bin/arm-none-eabi-
CXX     := $(PREFIX)g++
AS      := $(PREFIX)as
LD      := $(PREFIX)g++

PICASSO    := $(DEVKITPRO)/tools/bin/picasso
BIN2S      := $(DEVKITPRO)/tools/bin/bin2s
SMDHTOOL   := $(DEVKITPRO)/tools/bin/smdhtool
3DSXTOOL   := $(DEVKITPRO)/tools/bin/3dsxtool
BANNERTOOL := bannertool
MAKEROM    := makerom

TARGET   := godfield-3ds
ROMFS    := --romfs=romfs
BUILD    := build

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
INCLUDES := -Isrc -Ithird_party -I$(BUILD) -I$(LIBCTRU)/include -I$(PORTLIBS)/include
DEFINES  := -D__3DS__ -DCURL_STATICLIB
CXXFLAGS := -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-psabi -std=c++20 -ffunction-sections -fdata-sections $(ARCH) $(DEFINES) $(INCLUDES)
LDFLAGS  := -specs=3dsx.specs $(ARCH) -Wl,-Map,$(BUILD)/$(TARGET).map -Wl,--gc-sections -Wl,--wrap=poll
LIBS     := -L$(PORTLIBS)/lib -L$(LIBCTRU)/lib -lcitro2d -lcitro3d -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm

SRCS := \
	src/main.cpp \
	src/game/catalog.cpp \
	src/game/i18n.cpp \
	src/game/content.cpp \
	src/game/mods.cpp \
	src/game/cup.cpp \
	src/game/recording.cpp \
	src/game/replay.cpp \
	src/game/card_summary.cpp \
	src/game/decode.cpp \
	src/game/rules_engine.cpp \
	src/game/battle_director.cpp \
	src/game/battle_events.cpp \
	src/net/config.cpp \
	src/net/save_file.cpp \
	src/net/problems.cpp \
	src/net/http_client.cpp \
	src/net/soc_poll.cpp \
	src/net/dogfield_backend.cpp \
	src/net/official_backend.cpp \
	src/net/net_manager.cpp \
	src/net/log_server.cpp \
	src/audio/audio_manager.cpp \
	src/gfx/assets.cpp \
	src/gfx/image_decode.cpp \
	src/gfx/pictures.cpp \
	src/gfx/painter.cpp \
	src/gfx/stereo_renderer.cpp \
	src/ui/input.cpp \
	src/ui/app.cpp \
	src/ui/theme.cpp \
	src/ui/widgets.cpp \
	src/ui/screen_home_menu.cpp \
	src/ui/screen_bible.cpp \
	src/ui/screen_settings.cpp \
	src/ui/screen_controls.cpp \
	src/ui/screen_lobby.cpp \
	src/ui/screen_rooms.cpp \
	src/ui/screen_cup.cpp \
	src/ui/screen_replays.cpp \
	src/ui/screen_battle_top.cpp \
	src/ui/screen_battle_bottom.cpp

OBJS := $(patsubst src/%.cpp,$(BUILD)/obj/%.o,$(SRCS))
SHBIN_O := $(BUILD)/card3d_shbin.o


# An app that plays by itself with random buttons and taps, to run in an emulator for a long time.
monkey:
	$(MAKE) BUILD=build/monkey DEFINES="$(DEFINES) -DGODFIELD_LOG -DGODFIELD_MONKEY" 3dsx

# The same without pictures and sounds, which are taken from /3ds/godfield-3ds.3dsx, to send over a bad connection.
monkey-small:
	$(MAKE) BUILD=build/small ROMFS= DEFINES="$(DEFINES) -DGODFIELD_LOG -DGODFIELD_MONKEY -DGODFIELD_SMALL" 3dsx

# The normal app with its log, but like monkey-small without pictures and sounds.
log-small:
	$(MAKE) BUILD=build/log-small ROMFS= DEFINES="$(DEFINES) -DGODFIELD_LOG -DGODFIELD_SMALL" 3dsx

# The normal app, telling about frame times, memory and errors on port 17492: nc <3DS> 17492
log:
	$(MAKE) BUILD=build/log DEFINES="$(DEFINES) -DGODFIELD_LOG" 3dsx

.PHONY: all 3dsx cia assets test clean monkey monkey-small log log-small run_core run_replay run_recording

all: 3dsx cia

3dsx: $(BUILD)/$(TARGET).3dsx

cia: $(BUILD)/$(TARGET).cia

assets:
	python3 tools/build_assets.py

TEST_SRCS := src/game/catalog.cpp src/game/i18n.cpp src/game/content.cpp src/game/mods.cpp src/game/cup.cpp src/game/recording.cpp src/game/replay.cpp src/game/card_summary.cpp src/game/decode.cpp src/game/rules_engine.cpp \
	src/game/battle_director.cpp src/game/battle_events.cpp src/net/config.cpp src/net/save_file.cpp src/net/problems.cpp src/gfx/image_decode.cpp
TEST_OBJS := $(patsubst src/%.cpp,$(BUILD)/host/%.o,$(TEST_SRCS))
TEST_FLAGS := -std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -MMD -MP -Isrc -Ithird_party

$(BUILD)/host/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	g++ $(TEST_FLAGS) -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(TEST_OBJS)
	g++ $(TEST_FLAGS) $< $(TEST_OBJS) -o $@

-include $(TEST_OBJS:.o=.d)

# Recorded battles come from tools/record_games.mjs.
test: run_core run_replay run_recording

run_core run_replay run_recording: run_%: $(BUILD)/test_%
	$<

$(BUILD)/card3d.shbin: shaders/card3d.v.pica
	@mkdir -p $(BUILD)
	$(PICASSO) -o $@ $<

$(BUILD)/card3d_shbin.h $(BUILD)/card3d_shbin.s: $(BUILD)/card3d.shbin
	$(BIN2S) -a 4 -H $(BUILD)/card3d_shbin.h $< > $(BUILD)/card3d_shbin.s

$(SHBIN_O): $(BUILD)/card3d_shbin.s
	$(AS) -o $@ $<

$(BUILD)/obj/%.o: src/%.cpp $(BUILD)/card3d_shbin.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS) $(SHBIN_O)
	$(LD) $(LDFLAGS) $^ $(LIBS) -o $@

$(BUILD)/$(TARGET).smdh: meta/icon.png
	$(SMDHTOOL) --create "God Field" "God Field / Dogfield 3DS Client" "God-Field" $< $@

$(BUILD)/$(TARGET).3dsx: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).smdh $(shell find romfs -type f)
	$(3DSXTOOL) $< $@ $(ROMFS) --smdh=$(BUILD)/$(TARGET).smdh

$(BUILD)/banner.bnr: meta/banner.cgfx meta/banner.wav
	$(BANNERTOOL) makebanner -ci meta/banner.cgfx -a meta/banner.wav -o $@

$(BUILD)/$(TARGET).cia: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).smdh $(BUILD)/banner.bnr $(wildcard meta/logo.lz) meta/app.rsf $(shell find romfs -type f)
	$(MAKEROM) -f cia -o $@ -elf $(BUILD)/$(TARGET).elf -rsf meta/app.rsf -icon $(BUILD)/$(TARGET).smdh -banner $(BUILD)/banner.bnr $(if $(wildcard meta/logo.lz),-logo meta/logo.lz)

clean:
	rm -rf $(BUILD)

# A changed header rebuilds what includes it.
-include $(OBJS:.o=.d)
