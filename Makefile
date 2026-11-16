# Config Options
# Enabling debug going to disable USB MIDI
# DEBUG=1

# Target hardware:
#   make                  Daisy Seed2 DFM (Daisy bootloader, program in SRAM)
#   make BOARD=integrated Audrey integrated board (STM32H743VIT6 on the main
#                         board, PCM1808 + PCM5102A): program in internal flash
#                         after the Audrey bootloader, its own board class and
#                         pins; see src/hw/integrated/. The sound code is the same.
BOARD ?= integrated
ifneq ($(filter-out daisy integrated,$(BOARD)),)
$(error BOARD must be daisy (the default) or integrated)
endif

# CPU load in the log ("Processing Load %"), needs DEBUG=1: make METER=1
METER ?= 0

# libDaisy's Makefile treats any non-empty DEBUG as a debug build, this one only
# DEBUG=1: anything else would mix the two, so only 1 or empty is accepted
ifneq ($(filter-out 1,$(DEBUG)),)
$(error DEBUG must be 1 (log on USB) or empty (the default: USB MIDI, no log))
endif

ifeq ($(DEBUG), 1)
C_DEFS += -DINFS_LOG=1
endif

ifeq ($(METER), 1)
C_DEFS += -DMETER
endif

# Integrated board diagnostic: knob values, CPU load and loop rates in the log
# every 500 ms (needs DEBUG=1): make BOARD=integrated DEBUG=1 METER=1 KNOB_DIAG=1
KNOB_DIAG ?= 0
ifeq ($(KNOB_DIAG), 1)
C_DEFS += -DKNOB_DIAG
endif

# Auto-sleep test build (integrated board only): rest after 20 s idle instead of
# 20 min. For the release tests in specs/auto-sleep.md; never ship it:
# make BOARD=integrated SLEEP_TEST=1 (add DEBUG=1 for the "rest:" log lines)
SLEEP_TEST ?= 0
ifneq ($(filter-out 0 1,$(SLEEP_TEST)),)
$(error SLEEP_TEST must be 0 (the default: 20 min) or 1 (test build: 20 s))
endif
ifeq ($(SLEEP_TEST), 1)
ifneq ($(BOARD), integrated)
$(error SLEEP_TEST=1 is for BOARD=integrated only: the Daisy build has no auto-sleep)
endif
C_DEFS += -DSLEEP_TEST=1
endif

USE_DAISYSP_LGPL = 1

# Project Name
TARGET = Audrey-III

CPP_STANDARD = -std=c++17

LIBDAISY_DIR = lib/libDaisy
DAISYSP_DIR = lib/DaisySP
CMSIS_DSP_SRC_DIR = ${LIBDAISY_DIR}/Drivers/CMSIS-DSP/Source

ifeq ($(BOARD), integrated)
# Program in internal flash at 0x08020000, flashed through the Audrey bootloader
# (make BOARD=integrated program-dfu). bootloader-integrated.bin is built from
# DaisyBootloader/audrey and goes to 0x08000000 through ST's ROM DFU (hold SW1 at
# power-on, make BOARD=integrated program-boot). Each option set builds in its own folder,
# so switching METER or DEBUG never reuses objects compiled with other settings:
# build-integrated-nodebug/ (the default), build-integrated/ (DEBUG=1),
# build-integrated-meter/ (DEBUG=1 METER=1), with -knobdiag for KNOB_DIAG=1 and
# -sleeptest for SLEEP_TEST=1, so a test build's objects never end up in a release.
override BUILD_DIR = build-integrated$(if $(filter 1,$(DEBUG)),,-nodebug)$(if $(filter 1,$(METER)),-meter)$(if $(filter 1,$(KNOB_DIAG)),-knobdiag)$(if $(filter 1,$(SLEEP_TEST)),-sleeptest)
APP_TYPE = BOOT_NONE
LDSCRIPT = src/hw/core/core.lds
# Where DFU hosts see the program: the bootloader maps it to 0x08020000
FLASH_ADDRESS = 0x90040000
BOOT_BIN = bootloader-integrated.bin
else
# Daisy Bootloader - SRAM Linkage
override BUILD_DIR = build-daisy
APP_TYPE = BOOT_SRAM
LDSCRIPT = alt_sram.lds
BOOT_BIN = bootloader.bin
endif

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

ifeq ($(BOARD), integrated)
# No SDRAM on this board; add the platform files and the board class (IntegratedSeed)
CPP_SOURCES := $(CPP_SOURCES) \
	$(wildcard src/hw/core/*.cpp) \
	$(wildcard src/hw/integrated/*.cpp)
endif

# Core location, and generic Makefile.
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

ifeq ($(BOARD), integrated)
# The board's MCU, the board switch (hardware.h, hardware.cpp, app.cpp,
# mem_sections.h) and the log on the MCU's own USB port (PA11/PA12).
# libdaisy.a itself stays built for STM32H750xx: same die and register map
# (RM0433 covers both); the app doesn't use what differs (flash size, crypto).
C_DEFS := $(filter-out -DSTM32H750xx -DSTM32H750IB -DINFS_LOG_TARGET=daisy::LOGGER_EXTERNAL, $(C_DEFS)) \
	-DSTM32H743xx -DAUDREY_BOARD_CORE -DAUDREY_BOARD_INTEGRATED -DINFS_LOG_TARGET=daisy::LOGGER_INTERNAL
# Own start-up file: the ROM-loader check runs before RAM is touched (startup_core.c)
# (the .elf rule's prerequisites were expanded by the include: add the new object)
C_SOURCES := $(filter-out %/startup_stm32h750xx.c, $(C_SOURCES)) src/hw/core/startup_core.c
vpath %.c src/hw/core
$(BUILD_DIR)/$(TARGET).elf: $(BUILD_DIR)/startup_core.o
endif

libs:
	cd $(LIBDAISY_DIR) && $(MAKE)
	cd $(DAISYSP_DIR) && $(MAKE)

clean-libs:
	cd $(LIBDAISY_DIR) && $(MAKE) clean
	cd $(DAISYSP_DIR) && $(MAKE) clean
