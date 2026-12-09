#---------------------------------------------------------------------------------
# 妖怪ウォッチ セーブエディタ (3DS)
#   make        … .3dsx と .cia を作る
#   make 3dsx   … .3dsx だけ (Homebrew Launcher 用)
#   make cia    … .cia だけ
# 必要: devkitARM、libctru、citro2d、citro3d、picasso (citro2d が使う)、
#       makerom と bannertool (PATH に置くか、MAKEROM / BANNERTOOL で場所を指定)
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "DEVKITARM が設定されていません。devkitPro を入れて環境変数を設定してください")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

TARGET      := YokaiEditor
BUILD       := build
SOURCES     := source source/ui source/platform source/scenes source/yw2 ../core/src
INCLUDES    := source ../core/include
ROMFS       := romfs

APP_TITLE        := 妖怪ウォッチ セーブエディタ
APP_DESCRIPTION  := 妖怪ウォッチ2 のセーブを 3DS 上で編集
APP_AUTHOR       := Yo-kai Editor for 3DS
APP_PRODUCT_CODE := CTR-H-YKED
APP_UNIQUE_ID    := 0xF7E52
APP_VERSION      := 1.0.0

ICON        := assets/icon.png
BANNER_IMG  := assets/banner.png
BANNER_SND  := assets/banner.wav
RSF         := assets/app.rsf

MAKEROM    ?= makerom
BANNERTOOL ?= bannertool

#---------------------------------------------------------------------------------
ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS   := -g -Wall -O2 -mword-relocations -ffunction-sections $(ARCH) $(INCLUDE) -D__3DS__
CXXFLAGS := $(CFLAGS) -fno-rtti -std=gnu++17
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS     := -lcitro2d -lcitro3d -lctru -lm
LIBDIRS  := $(CTRULIB)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT  := $(CURDIR)/$(TARGET)
export TOPDIR  := $(CURDIR)
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))

export LD := $(CXX)
export OFILES   := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export APP_ICON := $(TOPDIR)/$(ICON)
export _3DSXFLAGS += --smdh=$(OUTPUT).smdh --romfs=$(CURDIR)/$(ROMFS)

.PHONY: all 3dsx cia clean

all: 3dsx cia

3dsx: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile $(OUTPUT).3dsx

$(BUILD):
	@mkdir -p $@

cia: 3dsx
	@$(BANNERTOOL) makesmdh -s "$(APP_TITLE)" -l "$(APP_DESCRIPTION)" -p "$(APP_AUTHOR)" -i $(ICON) -o $(BUILD)/icon.icn
	@$(BANNERTOOL) makebanner -i $(BANNER_IMG) -a $(BANNER_SND) -o $(BUILD)/banner.bnr
	@$(MAKEROM) -f cia -o $(OUTPUT).cia -elf $(OUTPUT).elf -rsf $(RSF) -target t -exefslogo \
		-icon $(BUILD)/icon.icn -banner $(BUILD)/banner.bnr \
		-DAPP_TITLE="YokaiEditor" -DAPP_PRODUCT_CODE="$(APP_PRODUCT_CODE)" -DAPP_UNIQUE_ID="$(APP_UNIQUE_ID)" \
		-DAPP_ROMFS="$(CURDIR)/$(ROMFS)" -major 1 -minor 0 -micro 0
	@echo "作成: $(notdir $(OUTPUT)).cia"

clean:
	@rm -rf $(BUILD) $(OUTPUT).3dsx $(OUTPUT).smdh $(OUTPUT).elf $(OUTPUT).cia

#---------------------------------------------------------------------------------
else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).3dsx: $(OUTPUT).elf $(OUTPUT).smdh
$(OUTPUT).elf: $(OFILES)
$(OUTPUT).smdh: $(APP_ICON)
	@smdhtool --create "$(APP_TITLE)" "$(APP_DESCRIPTION)" "$(APP_AUTHOR)" $(APP_ICON) $@

-include $(DEPENDS)

endif
