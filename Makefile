# Audrey III on the Audrey integrated board (STM32H743VIT6, PCM1808 + PCM5102A),
# from internal flash after the Audrey bootloader. Board class and pins in
# src/hw/integrated/.
#
# Options:
#   DEBUG=1       log on USB instead of USB MIDI
#   METER=1       CPU load in the log (needs DEBUG=1)
#   KNOB_DIAG=1   knob values, CPU load and loop rates in the log every 500 ms (needs DEBUG=1)
#   SLEEP_TEST=1  auto-sleep after 20 s idle instead of 20 min, for the release tests in
#                 specs/auto-sleep.md; never ship it
#
# Each option set builds in its own folder, so no build links objects compiled with
# other options: build/ for the release, build-debug/ for DEBUG=1, with -meter,
# -knobdiag and -sleeptest added for the others.

# libDaisy's Makefile treats any non-empty DEBUG as a debug build: only 1 or empty
ifneq ($(filter-out 1,$(DEBUG)),)
$(error DEBUG must be 1 (log on USB) or empty (the default: USB MIDI, no log))
endif
ifneq ($(filter-out 0 1,$(SLEEP_TEST)),)
$(error SLEEP_TEST must be 0 (the default: 20 min) or 1 (test build: 20 s))
endif

ifeq ($(DEBUG), 1)
C_DEFS += -DINFS_LOG=1
endif
ifeq ($(METER), 1)
C_DEFS += -DMETER
endif
ifeq ($(KNOB_DIAG), 1)
C_DEFS += -DKNOB_DIAG
endif
ifeq ($(SLEEP_TEST), 1)
C_DEFS += -DSLEEP_TEST=1
endif

override BUILD_DIR = build$(if $(filter 1,$(DEBUG)),-debug)$(if $(filter 1,$(METER)),-meter)$(if $(filter 1,$(KNOB_DIAG)),-knobdiag)$(if $(filter 1,$(SLEEP_TEST)),-sleeptest)

TARGET = Audrey-III
CPP_STANDARD = -std=c++17
USE_DAISYSP_LGPL = 1

LIBDAISY_DIR = lib/libDaisy
DAISYSP_DIR = lib/DaisySP
USB_TRANSFER_DIR = lib/usb-transfer/cpp

# The app goes to 0x08020000 (make program-dfu), which DFU hosts see at 0x90040000
# through the bootloader. bootloader.bin, built from DaisyBootloader/audrey, goes to
# 0x08000000 through ST's ROM DFU (hold SW1 at power-on, make program-boot).
LDSCRIPT = src/hw/core/core.lds
FLASH_ADDRESS = 0x90040000
BOOT_BIN = bootloader.bin

# Bare-metal firmware has no OS loader enforcing W^X on ELF program
# headers, so the RWX LOAD segment warning (binutils >= 2.39) is cosmetic.
# Older linkers (e.g. the Daisy toolchain's 2.36) don't know the option.
ifneq ($(shell arm-none-eabi-ld --help 2>/dev/null | grep -c no-warn-rwx-segments),0)
LDFLAGS += -Wl,--no-warn-rwx-segments
endif

# link.cpp reads the USB CDC class state (patched class, as libDaisy builds it)
C_INCLUDES = -Isrc/ -Ilib/ -I$(USB_TRANSFER_DIR) \
	-I$(LIBDAISY_DIR)/Middlewares/Patched/ST/STM32_USB_Device_Library/Class/CDC/Inc
C_USR_FLAGS = -ffast-math -funroll-loops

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
