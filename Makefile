# Config Options
# Enabling debug going to disable USB MIDI
# DEBUG=1

# Target: the Audrey integrated board (STM32H743VIT6 on the main board,
# PCM1808 + PCM5102A). The program runs from internal flash after the Audrey
# bootloader; board class and pins in src/hw/integrated/.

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
# every 500 ms (needs DEBUG=1): make DEBUG=1 METER=1 KNOB_DIAG=1
KNOB_DIAG ?= 0
ifeq ($(KNOB_DIAG), 1)
C_DEFS += -DKNOB_DIAG
endif

# Auto-sleep test build: rest after 20 s idle instead of 20 min. For the release
# tests in specs/auto-sleep.md; never ship it: make SLEEP_TEST=1 (add DEBUG=1 for
# the "rest:" and "plate check" log lines)
SLEEP_TEST ?= 0
ifneq ($(filter-out 0 1,$(SLEEP_TEST)),)
$(error SLEEP_TEST must be 0 (the default: 20 min) or 1 (test build: 20 s))
endif
ifeq ($(SLEEP_TEST), 1)
C_DEFS += -DSLEEP_TEST=1
endif

USE_DAISYSP_LGPL = 1

# Project Name
TARGET = Audrey-III

CPP_STANDARD = -std=c++17

LIBDAISY_DIR = lib/libDaisy
DAISYSP_DIR = lib/DaisySP
CMSIS_DSP_SRC_DIR = ${LIBDAISY_DIR}/Drivers/CMSIS-DSP/Source

# Program in internal flash at 0x08020000, flashed through the Audrey bootloader
# (make program-dfu). bootloader.bin is built from
# DaisyBootloader/audrey and goes to 0x08000000 through ST's ROM DFU (hold SW1 at
# power-on, make program-boot). Each option set builds in its own folder, so
# switching METER, DEBUG or SLEEP_TEST never reuses objects compiled with other
# settings: build-integrated-nodebug/ (the default), build-integrated/ (DEBUG=1),
# build-integrated-meter/ (DEBUG=1 METER=1), with -knobdiag for KNOB_DIAG=1 and
# -sleeptest for SLEEP_TEST=1, so a test build's objects never end up in a release.
override BUILD_DIR = build-integrated$(if $(filter 1,$(DEBUG)),,-nodebug)$(if $(filter 1,$(METER)),-meter)$(if $(filter 1,$(KNOB_DIAG)),-knobdiag)$(if $(filter 1,$(SLEEP_TEST)),-sleeptest)
APP_TYPE = BOOT_NONE
LDSCRIPT = src/hw/core/core.lds
# Where DFU hosts see the program: the bootloader maps it to 0x08020000
FLASH_ADDRESS = 0x90040000
BOOT_BIN = bootloader.bin

# Bare-metal firmware has no OS loader enforcing W^X on ELF program
# headers, so the RWX LOAD segment warning (binutils >= 2.39) is cosmetic.
# Older linkers (e.g. the Daisy toolchain's 2.36) don't know the option.
ifneq ($(shell arm-none-eabi-ld --help 2>/dev/null | grep -c no-warn-rwx-segments),0)
LDFLAGS += -Wl,--no-warn-rwx-segments
endif

USB_TRANSFER_DIR = lib/usb-transfer/cpp

# link.cpp reads the USB CDC class state (patched class, as libDaisy builds it)
C_INCLUDES = -Isrc/ -Ilib/ -I$(USB_TRANSFER_DIR) \
	-I$(LIBDAISY_DIR)/Middlewares/Patched/ST/STM32_USB_Device_Library/Class/CDC/Inc
C_USR_FLAGS = -ffast-math -funroll-loops
# The log runs on the MCU's own USB port (PA11/PA12)
C_DEFS += -DINFS_LOG_TARGET=daisy::LOGGER_INTERNAL
C_DEFS += -DMINI_AUDREY_BUILD

CPP_SOURCES = \
	main.cpp \
	app.cpp \
	src/settings.cpp \
	$(wildcard src/core/*.cpp) \
	$(wildcard src/transfer/*.cpp) \
	$(wildcard $(USB_TRANSFER_DIR)/usb_transfer/*.cpp) \
	$(wildcard src/hw/*.cpp) \
	$(wildcard src/ui/*.cpp) \
	$(wildcard src/hw/core/*.cpp) \
	$(wildcard src/hw/integrated/*.cpp)

# Core location, and generic Makefile.
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

# The board's MCU. libdaisy.a itself stays built for STM32H750xx: same die and
# register map (RM0433 covers both); the app doesn't use what differs (flash
# size, crypto).
C_DEFS := $(filter-out -DSTM32H750xx -DSTM32H750IB, $(C_DEFS)) -DSTM32H743xx
# Own start-up file: the ROM-loader check runs before RAM is touched (startup_core.c)
# (the .elf rule's prerequisites were expanded by the include: add the new object)
C_SOURCES := $(filter-out %/startup_stm32h750xx.c, $(C_SOURCES)) src/hw/core/startup_core.c
vpath %.c src/hw/core
$(BUILD_DIR)/$(TARGET).elf: $(BUILD_DIR)/startup_core.o

libs:
	cd $(LIBDAISY_DIR) && $(MAKE)
	cd $(DAISYSP_DIR) && $(MAKE)

clean-libs:
	cd $(LIBDAISY_DIR) && $(MAKE) clean
	cd $(DAISYSP_DIR) && $(MAKE) clean
