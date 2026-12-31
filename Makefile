ifeq ($(strip $(DEVKITARM)),)
$(error "Falta DEVKITARM (instala devkitPro o usa GitHub Actions)")
endif
include $(DEVKITARM)/ds_rules

GAME_TITLE     := Roblox DS
GAME_SUBTITLE1 := 4 juegos
GAME_SUBTITLE2 := Homebrew

TARGET   := roblox_ds
BUILD    := build
SOURCES  := source
DATA     := data
INCLUDES := source

ARCH     := -march=armv5te -mtune=arm946e-s -mthumb
CFLAGS   := -g -Wall -O2 -ffunction-sections -fdata-sections $(ARCH) $(INCLUDE) -DARM9 -D__NDS__
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=ds_arm9.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS     := -lfilesystem -lfat -lnds9 -lm
LIBDIRS  := $(LIBNDS) $(PORTLIBS)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT   := $(CURDIR)/$(TARGET)
export NITRO_FILES := $(CURDIR)/nitrofiles
export VPATH    := $(foreach d,$(SOURCES),$(CURDIR)/$(d)) $(foreach d,$(DATA),$(CURDIR)/$(d))
export DEPSDIR  := $(CURDIR)/$(BUILD)
CFILES   := $(foreach d,$(SOURCES),$(notdir $(wildcard $(d)/*.c)))
BINFILES := $(filter-out music_%,$(foreach d,$(DATA),$(notdir $(wildcard $(d)/*.bin))))
export LD := $(CC)
export OFILES_BIN := $(addsuffix .o,$(BINFILES))
export OFILES_SRC := $(CFILES:.c=.o)
export OFILES     := $(OFILES_BIN) $(OFILES_SRC)
export HFILES     := $(addsuffix .h,$(subst .,_,$(BINFILES)))
export INCLUDE  := $(foreach d,$(INCLUDES),-iquote $(CURDIR)/$(d)) \
                   $(foreach d,$(LIBDIRS),-I$(d)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach d,$(LIBDIRS),-L$(d)/lib)

.PHONY: $(BUILD) clean
$(BUILD):
	@mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).nds
else
$(OUTPUT).nds : $(OUTPUT).elf
$(OUTPUT).elf : $(OFILES)
$(OFILES_SRC) : $(HFILES)
%.bin.o %_bin.h : %.bin
	@echo $(notdir $<)
	@$(bin2o)
-include $(DEPSDIR)/*.d
endif
