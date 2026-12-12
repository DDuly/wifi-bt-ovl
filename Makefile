TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET   := wifi-bt-ovl
BUILD    := build
SOURCES  := source

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CXXFLAGS := -g -Wall -O2 -ffunction-sections $(ARCH) -D__SWITCH__ \
            -I$(TOPDIR)/$(SOURCES) \
            -I$(TOPDIR)/libs/libtesla/include \
            -I$(DEVKITPRO)/libnx/include \
            -I$(DEVKITPRO)/portlibs/switch/include \
            -fno-rtti -fno-exceptions -std=gnu++17

LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(TARGET).map
LIBS     := -ltesla -lnx
LIBDIRS  := $(DEVKITPRO)/libnx $(TOPDIR)/libs/libtesla

all: $(TARGET).ovl

$(TARGET).ovl: $(TARGET).nro
	cp $< $@

$(TARGET).nro: $(TARGET).elf
	elf2nro $< $@ --special_section=.rodata

$(TARGET).elf: $(SOURCES)/main.cpp
	mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $(BUILD)/main.o
	$(CXX) $(LDFLAGS) $(BUILD)/main.o -o $@ \
		$(foreach dir,$(LIBDIRS),-L$(dir)/lib) \
		$(LIBS)

clean:
	rm -rf $(BUILD) $(TARGET).elf $(TARGET).nro $(TARGET).ovl $(TARGET).map

.PHONY: all clean
