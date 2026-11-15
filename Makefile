#---------------------------------------------------------------------------------
# GitHub3DS
#
#   make            builds the 3dsx and the cia, in out/
#   make 3dsx       only the 3dsx
#   make cia        only the cia
#   make clean
#
#---------------------------------------------------------------------------------
.SUFFIXES:
.DELETE_ON_ERROR:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/3ds_rules

APP_NAME         := github3ds
APP_PROCESS_NAME := GitHub3DS
APP_TITLE        := GitHub3DS
APP_DESCRIPTION  := Download files from GitHub
APP_AUTHOR       := Artendo
APP_UNIQUE_ID    := 0xF133D
APP_PRODUCT_CODE := CTR-P-GH3D

VERSION          := 1.0.2

TARGET   := $(APP_NAME)
BUILD    := build
OUT      := out
SOURCES  := source
META     := cia
IMG      := img


ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

INCLUDE  := -I$(CURDIR)/$(SOURCES) -I$(CTRULIB)/include -I$(PORTLIBS)/include

DEFINES  := -D__3DS__ -DAPP_NAME='"$(APP_NAME)"' -DAPP_TITLE='"$(APP_TITLE)"'

WARNINGS := -Wall -Wextra -Wno-missing-field-initializers

CFLAGS   := -g -O2 -mword-relocations -ffunction-sections -fdata-sections \
            $(ARCH) $(DEFINES) $(INCLUDE) $(WARNINGS)
CXXFLAGS := $(CFLAGS) -std=gnu++11 -fno-rtti -fno-exceptions
ASFLAGS  := -g $(ARCH)
LDFLAGS  := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(BUILD)/$(TARGET).map -Wl,--gc-sections

LIBS     := -lcitro2d -lcitro3d -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm
LIBPATHS := -L$(CTRULIB)/lib -L$(PORTLIBS)/lib

CPPFILES := $(shell find $(SOURCES) -name '*.cpp' 2>/dev/null)
CFILES   := $(shell find $(SOURCES) -name '*.c' 2>/dev/null)
OFILES   := $(addprefix $(BUILD)/,$(CPPFILES:.cpp=.o) $(CFILES:.c=.o))
DEPFILES := $(OFILES:.o=.d)

ELF      := $(OUT)/$(TARGET).elf
SMDH     := $(OUT)/$(TARGET).smdh
3DSX     := $(OUT)/$(TARGET).3dsx
CIA      := $(OUT)/$(TARGET).cia

MAKEROM    ?= makerom
BANNERTOOL ?= bannertool

.PHONY: all 3dsx cia clean

all: 3dsx cia
3dsx: $(3DSX)
cia: $(CIA)

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo $<
	@$(CXX) -MMD -MP -MF $(BUILD)/$*.d $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo $<
	@$(CC) -MMD -MP -MF $(BUILD)/$*.d $(CFLAGS) -std=gnu17 -c $< -o $@


$(ELF): $(OFILES)
	@mkdir -p $(OUT)
	@echo linking $(notdir $@)
	@$(CXX) $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@

$(SMDH): $(IMG)/icon.png Makefile
	@mkdir -p $(OUT)
	@smdhtool --create "$(APP_TITLE)" "$(APP_DESCRIPTION)" "$(APP_AUTHOR)" $< $@

$(3DSX): $(ELF) $(SMDH)
	@3dsxtool $(ELF) $@ --smdh=$(SMDH)
	@echo built ... $(notdir $@) $(VERSION)

$(BUILD)/banner.bnr: $(META)/banner.png $(META)/audio.wav
	@mkdir -p $(BUILD)
	@$(BANNERTOOL) makebanner -i $(META)/banner.png -a $(META)/audio.wav -o $@ > /dev/null

$(BUILD)/icon.icn: $(IMG)/icon.png Makefile
	@mkdir -p $(BUILD)
	@$(BANNERTOOL) makesmdh -s "$(APP_TITLE)" -l "$(APP_DESCRIPTION)" -p "$(APP_AUTHOR)" \
		-i $< -f "nosavebackups,visible" -o $@ > /dev/null

$(CIA): $(ELF) $(BUILD)/banner.bnr $(BUILD)/icon.icn $(META)/app.rsf
	@mkdir -p $(OUT)
	@$(MAKEROM) -f cia -o $@ -target t -exefslogo -elf $(ELF) -rsf $(META)/app.rsf \
		-banner $(BUILD)/banner.bnr -icon $(BUILD)/icon.icn \
		-DAPP_TITLE="$(APP_PROCESS_NAME)" -DAPP_PRODUCT_CODE="$(APP_PRODUCT_CODE)" \
		-DAPP_UNIQUE_ID="$(APP_UNIQUE_ID)"
	@echo built ... $(notdir $@)

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -rf $(BUILD) $(OUT)
	@echo clean!

-include $(DEPFILES)