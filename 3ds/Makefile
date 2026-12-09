#---------------------------------------------------------------------------------
# 妖怪ウォッチ セーブエディタ (3DS)
#   make        … .3dsx と .cia を作る
#   make 3dsx   … .3dsx だけ (Homebrew Launcher 用)
#   make cia    … .cia だけ
# 必要: devkitARM、libctru、citro2d、citro3d (devkitPro の 3ds-dev 一式)、
#       makerom と bannertool (この 3ds フォルダに置くか PATH に通す。MAKEROM= / BANNERTOOL= で場所も指定できる)
# アイコン (assets/icon.smdh) は tools/make_smdh.py で作ったものを使う (日本語のタイトルを文字化けさせないため)
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "DEVKITARM が設定されていません。devkitPro を入れて環境変数を設定してください")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

TARGET      := YokaiEditor
BUILD       := build
SOURCES     := source source/ui source/platform source/scenes ../core/src
INCLUDES    := source ../core/include
ROMFS       := romfs

APP_TITLE        := 妖怪ウォッチ セーブエディタ
APP_DESCRIPTION  := 妖怪ウォッチ2・3・バスターズのセーブを 3DS 上で編集
APP_AUTHOR       := WVYYYVW
APP_PRODUCT_CODE := CTR-H-YKED
APP_UNIQUE_ID    := 0xF7E52
APP_VERSION      := 1.5.0

ICON        := assets/icon.png
SMDH        := assets/icon.smdh
BANNER_IMG  := assets/banner.png
# HOME メニューのバナーは静止画 (banner.png)。動くバナー (assets/banner.cgfx) は make BANNER3D=1 のときだけ使う
BANNER_CGFX := $(if $(BANNER3D),assets/banner.cgfx,)
BANNER_SND  := assets/banner.wav
RSF         := assets/app.rsf

# この フォルダに makerom(.exe) / bannertool(.exe) があればそれを使う
MAKEROM    ?= $(if $(wildcard makerom.exe makerom),./makerom,makerom)
BANNERTOOL ?= $(if $(wildcard bannertool.exe bannertool),./bannertool,bannertool)

#---------------------------------------------------------------------------------
ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS   := -g -Wall -O2 -mword-relocations -ffunction-sections $(ARCH) $(INCLUDE) -D__3DS__ \
            -DAPP_VERSION_STR=\"$(APP_VERSION)\" -DAPP_AUTHOR_STR=\"$(APP_AUTHOR)\"
CXXFLAGS := $(CFLAGS) -fno-rtti -std=gnu++17
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS     := -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lcitro2d -lcitro3d -lctru -lm
LIBDIRS  := $(CTRULIB) $(PORTLIBS)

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
export APP_SMDH := $(TOPDIR)/$(SMDH)
export _3DSXFLAGS += --smdh=$(OUTPUT).smdh --romfs=$(CURDIR)/$(ROMFS)

.PHONY: all 3dsx cia clean

all: 3dsx cia

3dsx: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile $(OUTPUT).3dsx

$(BUILD):
	@mkdir -p $@

# makerom / bannertool は Windows ではふつうの exe なので、パスはこのフォルダからの相対で渡す
cia: 3dsx
	@$(BANNERTOOL) makebanner $(if $(and $(BANNER_CGFX),$(wildcard $(BANNER_CGFX))),-ci $(BANNER_CGFX),-i $(BANNER_IMG)) -a $(BANNER_SND) -o $(BUILD)/banner.bnr
	@$(MAKEROM) -f cia -o $(TARGET).cia -elf $(TARGET).elf -rsf $(RSF) -target t -exefslogo \
		-icon $(SMDH) -banner $(BUILD)/banner.bnr \
		-DAPP_TITLE=YokaiEditor -DAPP_PRODUCT_CODE=$(APP_PRODUCT_CODE) -DAPP_UNIQUE_ID=$(APP_UNIQUE_ID) \
		-DAPP_ROMFS=$(ROMFS) -major $(word 1,$(subst ., ,$(APP_VERSION))) -minor $(word 2,$(subst ., ,$(APP_VERSION))) -micro $(word 3,$(subst ., ,$(APP_VERSION)))
	@echo "作成: $(TARGET).cia"

clean:
	@rm -rf $(BUILD) $(OUTPUT).3dsx $(OUTPUT).smdh $(OUTPUT).elf $(OUTPUT).cia

#---------------------------------------------------------------------------------
else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).3dsx: $(OUTPUT).elf $(OUTPUT).smdh
$(OUTPUT).elf: $(OFILES)
$(OUTPUT).smdh: $(APP_SMDH)
	@cp $< $@

# assets/icon.smdh は作ったものをそのまま使う。3ds_rules の「%.smdh」のルールは、Makefile が
# icon.smdh より新しいと、既定のアイコンで上書きしてしまうので、何もしないルールで止める
$(APP_SMDH): ;

-include $(DEPENDS)

endif
