# Spotykach Hardware Test Firmware

This project can be used to quickly test and verify the functionality
of the Spotykach hardware.

Test firmware prepared by Nick Donaldson, Infrasonic Audio LLC and licensed under
MIT license.

## Setup

Clone the repo recursively or run `git submodule update --init --recursive`
to update submodules (libDaisy + DaisySP)

Note that the ws2812 driver requires a slight modification to libDaisy,
as such the libDaisy submodule commit ref points at a specific branch within
the Infrasonic Audio fork, containing a few other modifications as well, namely
within the MIDI classes. See code for example usage.

## Compiling and Installing

### Installing the Bootloader

_NOTE: you must have physical access to the Daisy Seed itself in order to flash the bootloader onto the Seed_

The firmware depends on the official v6.2 version of the Daisy Bootloader at minimum, though the [custom bootloader](https://github.com/bleeptools/spotykach-mkII/raw/a6282f8d5ba4e849185d115894ad71150e5e8237/bootloader-spotykach-v1.bin) should be used for production units.
You must install the bootloader onto the seed FIRST before doing anything else.

**This only needs to be done once per seed**

To install the Daisy bootloader you must first put the Seed into ST System Bootloader mode:

1. Connect the Seed to your computer with a USB cable using its built-in USB Micro-B connector
2. Hold down the BOOT button and press the RESET button once
3. Open a terminal and navigate (`cd`) to the root directory of this repository (the one containing the `Makefile`)
4. Program the bootloader into internal flash by invoking `make program-boot` from a terminal

Alternatively you can use the [Daisy Web Programmer](https://electro-smith.github.io/Programmer/) to install the bootloader.

1. First, download the [bootloader binary]([https://raw.githubusercontent.com/electro-smith/libDaisy/master/core/dsy_bootloader_v6_2-extdfu-2000ms.bin](https://github.com/bleeptools/spotykach-mkII/raw/a6282f8d5ba4e849185d115894ad71150e5e8237/bootloader-spotykach-v1.bin)
2. Connect the Seed to your computer via its built-in USB Micro-B connector
3. Hold down the BOOT button and press the RESET button once
4. Open the [Daisy Web Programmer](https://electro-smith.github.io/Programmer/) web app in Chrome
5. Pair with the Seed as per the instructions on the Web Programmer (should show up as "DFU in FS Mode")
6. Use the "Browse..." button to select the bootloader binary you downloaded
7. Program it onto the Seed using the "Program" button.

**IMPORTANT**: DO NOT use the "Flash Bootloader Image" button in the Daisy Web Programmer to program the bootloader.
That feature of the web programmer uses an older out-of-date version of the Daisy Bootloader that will not work correctly.

## Compiling the Firmware

First you must build the libraries. For convenience there is a target in the `Makefile` for this, so you
simply need to run the following command from a terminal (in the root directory of this repository):

`make -j8 libs`

_Note: The `-j8` flag runs make with 8 parallel jobs, feel free to change the number. It works best
if you use the number of cores (including hyperthread cores) on your machine._

Then, build the actual firmware code:

`make -j8`

If successful the compiled binaries will end up in the `build/` directory along with many other
intermediate build files:

```
spotykach-hwtest.bin
spotykach-hwtest.elf
```

The `.elf` file is mainly used for debugging. The `.bin` file is the one that the DFU
utilities will flash onto the Seed.

Invoke the `make` command with `DEBUG=1` before it in order to enable logging via the internal
USB connector:

`make clean && DEBUG=1 make -j8`

Note that if Debug Logging is enabled, execution will halt until serial monitor is attached
to display the USB serial output. This is so you don't miss the logging from the SD card test.

## Flashing the Firmware

The bootloader version used in this project enables USB DFU firmware updating from the _external_
USB port - i.e. the USB-C port on the rear of the main PCB, NOT the one on the Seed. Application
firmware can only be flashed using the USB-C port.

Before flashing the firmware, ensure the Seed is properly seated on the female headers on the PCB
and that connecting the USB-C connector to power successfully powers the Seed and PCB.

### Option 1: Using `make`

1. Compile the firmware using the steps above
2. Connect the USB-C connector on the main PCB to the computer (ensure the cable is not power-only)
3. Press the RESET button on the Seed once and release it. The red LED on the seed will pulse slowly.
4. Within 2 seconds of releasing RESET, press the BOOT button once and release it.
5. The red LED should flash several times quickly and then resume pulsing slowly.
6. Run the command `make program-dfu` from a terminal

Once finished, the device will automatically boot the new firmware.

### Option 2: From a precompiled .bin file

1. Download the .bin file for the firmware (someone will need to provide a compiled .bin file)
2. Connect the USB-C connector on the main PCB to the computer (ensure the cable is not power-only)
3. Press the RESET button on the Seed once and release it. The red LED on the seed will pulse slowly.
4. Within 2 seconds of releasing RESET, press the BOOT button once and release it.
5. The red LED should flash several times quickly and then resume pulsing slowly. This indicates that the Seed is in bootloader / firmware update mode.
6. Go to the [Daisy Web Programmer](https://electro-smith.github.io/Programmer/) in Chrome and pair with the device named "Daisy Bootloader"
7. Select the .bin file you downloaded using "Choose file..."
8. Click "Program" at the bottom to program the firmware

Wait for the process to finish. Once finished, the seed should automatically reboot and
run the firmware after a two-second delay.

### ⚠️ A Word of Caution

For any of these flashing workflows using the Daisy Web Programmer, make
*extra sure* that you are in the correct bootloader mode (ST or Daisy)
and that you choose the correct file.

The official Daisy Web Programmer will gladly attempt to flash any file, even
a completely random file, into any flash address on the chip without proper validation.
This can "brick" (temporarily) the device and require reinstallation of either the
bootloader, the firmware binary, or both.

## Description of Firmware

This firmware is designed to relatively quickly verify aspects of PCB hardware
without (necessarily) requiring debug logs etc.

The firmware behaves as follows:

**Audio**

The audio pipeline is configured to run at 48kHz with a 16 sample block size, and
simply act as a passthrough - the samples from the codec input are copied directly
to the codec output without modification. This allows easy verification that the
audio buffers and headphone amp are working as intended, simply provide a signal
into one or both of the inputs and monitor the output(s) while adjusting the gain
potentiometers.

**Analog Controls**

The analog control potentiometers that are read by the ADCs (via multiplexers) can
be tested by turning them their full range. The approximate position of the most
recently adjusted control will display in green LEDs on the rings around the pitch
potentiometers for the corresponding side.

The code contains rough scaling to achieve full 0-1 range of readings from the ADCs,
since there is some loss in range due to the analog circuits (the raw readings will
never reach the true min or max digital value).

There is also ample smoothing and idle band configuration for the pots to prevent noise
in the readings from inadvertently switching the ring display to a pot that is not
currently being moved. This may vary by unit and by revision, and should be adjusted
accordingly.

The Spotkyach slider does not activate either ring, rather it adjusts the brightness
of the adjacent LED.

**Switches (shift registers)**

Each 3-position switch will show its current position on an adjacent LED.
All switches except for the MODE A/B/C switch will change the color of an adjacent
LED between red, green, or blue depending on the switch position. The MODE A/B/C
switch will show its position on one of the three adjacent LEDs (in red).

The tap tempo button will illuminate the "clock" LED in white while pressed down.

**CV Inputs**

Each CV input will adjust the brightness level and color of an LED on the board proportional
to the CV level. Positive voltages will be displayed in red, negative voltages in blue.

The Spotykach CV input is summed with the slider position to determine the resulting LED level.

**Gate Inputs**

The gate input jacks can be connected to the source of an external ~5V gate (or self-patched
to GATE OUT A). When the incoming gate is HIGH, the LED next to the adjacent gate output jack will
display in red.

**Gate/CV Outputs**

Gate outputs will toggle between low and high every 0.5s ad infinitum. You can monitor this
by self patching to a gate input, or patching out to some other gate receiver (e.g. an envelope
eurorack module).

CV Outputs will produce a very rough approximate 1Hz unipolar sine wave. This is NOT
indicative of the actual possible sample rate of the DAC - it's using simple software-timed
polling writes (at only ~500Hz) whereas real hardware would more likely use a much higher
sample rate and (optionally) buffered DMA writes for the DAC.

**MIDI Input (TRS)**

The MIDI TRS input (Type-A) responds to note on/off on any channel with a very quick and dirty
monophonic synthesizer code. Eight detuned triangle waves will be turned on and off (with no envelope)
and adjusted to the pitch of the incoming note. This can be monitored on the headphone or direct outputs.

**MIDI Output (TRS)**

Similar to the gate outputs, the MIDI TRS (Type-A) output will produce alternating note on and off messages
every 0.5s forever, on MIDI Channel 1. This can be observed by any device that can accept TRS or DIN MIDI.

**Front Panel Touch Pads (MPR121)**

The touch pads on the front panel,  when touched, will cause the nearest LED to illuminate white for the
duration of the touch, allowing easy verification of the touch pad signals.

_Note: if the JST cable is not connected to the front panel, the leds will randomly blink white on and off -
this is normal, it means the I2C readings are just random garbage. Code could be added to prevent polling
the mpr121 if the I2C initialization is not successful_

**SD Card Reader**

The SD Card Reader can be tested by uncommenting `testSDCard()` in the init function of `app.cpp`

This is not enabled by default because it's blocking and takes about 10s. You should also enable debug
Logging to see the terminal output if you do this (see the compiling section for details).
