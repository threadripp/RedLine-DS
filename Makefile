#---------------------------------------------------------------------------------
# Nintendo DS homebrew Makefile (devkitPro / devkitARM)
#---------------------------------------------------------------------------------
.SUFFIXES:
.SECONDARY:
.PHONY: all clean

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. Run this from a devkitPro MSYS2 shell.")
endif

include $(DEVKITARM)/ds_rules

TARGET   := dsi_drag_racer
BUILD    := build
SOURCES  := source
INCLUDES :=

CFLAGS   := -g -Wall -O2 -ffunction-sections -fdata-sections
CFLAGS   += $(ARCH)
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS  := $(ARCH)
LDFLAGS  := -specs=ds_arm9.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS     := -lnds9
LIBDIRS  := $(LIBNDS)

