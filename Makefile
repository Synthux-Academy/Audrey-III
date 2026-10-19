# Config Options
# Enabling debug going to disable USB MIDI
# DEBUG=1

ifeq ($(DEBUG), 1)
C_DEFS += -DINFS_LOG=1
endif

# Background SDRAM pattern test, results in the serial log (needs DEBUG=1)
SDRAM_TEST ?= 0
ifeq ($(SDRAM_TEST), 1)
C_DEFS += -DSDRAM_TEST
endif

USE_DAISYSP_LGPL = 1

# Project Name
TARGET = Audrey-III

CPP_STANDARD = -std=c++17

LIBDAISY_DIR = lib/libDaisy
DAISYSP_DIR = lib/DaisySP
CMSIS_DSP_SRC_DIR = ${LIBDAISY_DIR}/Drivers/CMSIS-DSP/Source

# Daisy Bootloader - SRAM Linkage
APP_TYPE = BOOT_SRAM
LDSCRIPT = alt_sram.lds
BOOT_BIN = bootloader.bin

# Bare-metal firmware has no OS loader enforcing W^X on ELF program
# headers, so the RWX LOAD segment warning (binutils >= 2.39) is cosmetic.
# Older linkers (e.g. the Daisy toolchain's 2.36) don't know the option.
ifneq ($(shell arm-none-eabi-ld --help 2>/dev/null | grep -c no-warn-rwx-segments),0)
LDFLAGS += -Wl,--no-warn-rwx-segments
endif

C_INCLUDES = -Isrc/ -Ilib/
C_USR_FLAGS = -ffast-math -funroll-loops
C_DEFS += -DINFS_LOG_TARGET=daisy::LOGGER_EXTERNAL
C_DEFS += -DMINI_AUDREY_BUILD

CPP_SOURCES = \
	main.cpp \
	app.cpp \
	$(wildcard src/core/*.cpp) \
	$(wildcard src/hw/*.cpp) \
	$(wildcard src/ui/*.cpp) \
	$(wildcard src/memory/*.cpp)

# Core location, and generic Makefile.
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

libs:
	cd $(LIBDAISY_DIR) && $(MAKE)
	cd $(DAISYSP_DIR) && $(MAKE)

clean-libs:
	cd $(LIBDAISY_DIR) && $(MAKE) clean
	cd $(DAISYSP_DIR) && $(MAKE) clean
