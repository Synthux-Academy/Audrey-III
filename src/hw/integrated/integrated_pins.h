#pragma once

// Audrey integrated board (make BOARD=integrated): the one pin table for this
// board. The Audrey firmware (src/hw/hardware.cpp), the board class
// (integrated_seed.cpp) and the hardware test (Audrey/Bring-up/integrated/
// audrey_hwtest_integrated) take every MCU pin from here, and the pin check
// (Audrey/Bring-up/integrated/tools/pin_check.py) reads this file.
//
// Board: Audrey IV main board with an STM32H743VIT6 (LQFP-100), PCM1808 ADC and
// PCM5102A DAC, rev A, schematic installed 16 Oct 2026 15:52
// (Audrey/Main board integrated/). Pins checked against a fresh netlist of it
// (Audrey/Docs/INTEGRATED-FIRMWARE-PLAN.md section 3).
//
// Format, for the pin check: one pin per line,
//   constexpr Pin kName = Pin(PORTx, n); // net <netlist net name>: what it does
// "net (open)" marks a pad that is deliberately unconnected (board ID bits).
// Every pin not listed here is unconnected or a power pin: leave it in its reset
// state (analog). Never configure PA13/PA14 (SWD). Port G is not bonded on
// LQFP-100.

#include "daisy_core.h"

namespace synthux {
namespace integrated {
namespace pins {

using daisy::Pin;
using daisy::PORTA;
using daisy::PORTB;
using daisy::PORTC;
using daisy::PORTD;
using daisy::PORTE;

// --- Audio: SAI1, as on the Daisy Seed2 DFM. Block A master TX to the DAC,
// block B synchronous RX from the ADC, 24-bit, 48 kHz. Each line has 33 R in series.
constexpr Pin kSaiMclk = Pin(PORTE, 2); // net /SAI_MCLK_S: SAI1_MCLK_A -> PCM1808 SCKI (PCM5102A SCK is tied to GND)
constexpr Pin kSaiSdB  = Pin(PORTE, 3); // net SAI_SD_B: SAI1_SD_B (RX) <- PCM1808 DOUT
constexpr Pin kSaiFs   = Pin(PORTE, 4); // net /SAI_LRCK_S: SAI1_FS_A -> LRCK of both codecs
constexpr Pin kSaiSck  = Pin(PORTE, 5); // net /SAI_BCK_S: SAI1_SCK_A -> BCK of both codecs
constexpr Pin kSaiSdA  = Pin(PORTE, 6); // net /SAI_SD_A_S: SAI1_SD_A (TX) -> PCM5102A DIN

// --- Audio enables
constexpr Pin kDacXsmt = Pin(PORTD, 14); // net DAC_XSMT: PCM5102A soft mute, low = muted. R163 10k pull-up: plays if not driven
constexpr Pin kAmpEn   = Pin(PORTD, 11); // net AMP_EN: U24 AND (with SUP_OK) -> LM4809 SHDN. R131 4k7 pull-down: amp off at reset

// --- LEDs
constexpr Pin kLedData = Pin(PORTC, 6);  // net /LED_DATA: TIM3_CH1 (AF2) -> R13 470R -> D5 (0), D8 (1), D9 (2, centre), D10 ... D16 (7), goggle (8-39)
constexpr Pin kLedEn   = Pin(PORTD, 10); // net LED_EN: U7 SY6280 EN (VLED from VBUS). R125 100k pull-down: LEDs dark until driven high

// --- Knobs on their own ADC pins (by RV reference; each RV keeps its Daisy-board function)
constexpr Pin kPotRv14 = Pin(PORTA, 4); // net /Pot_8: RV14 low pass
constexpr Pin kPotRv15 = Pin(PORTA, 7); // net /Pot_9: RV15 output volume
constexpr Pin kPotRv16 = Pin(PORTC, 5); // net /Pot_10: RV16 delay send
constexpr Pin kPotRv18 = Pin(PORTA, 5); // net /Pot_11: RV18 delay speed
constexpr Pin kPotRv19 = Pin(PORTC, 4); // net /Pot_12: RV19 delay repeats
constexpr Pin kPotRv20 = Pin(PORTA, 0); // net /Pot_13: RV20 slide fader (envelope decay)
constexpr Pin kPotRv2  = Pin(PORTB, 0); // net /Pot_14: RV2 pump

// --- Mux U11 (CD4051): X0 GND, X1 RV7, X2 RV6, X3 RV12, X4 RV1, X5 RV9, X6 RV11, X7 GND
constexpr Pin kMuxOut = Pin(PORTB, 1);  // net /MUX_OUT: U11 common X -> ADC
constexpr Pin kMuxA   = Pin(PORTB, 12); // net /MUX_ADDR_A: U11 A. Output only: EXTI12 belongs to CLK_IN (PD12)
constexpr Pin kMuxB   = Pin(PORTB, 13); // net /MUX_ADDR_B: U11 B
constexpr Pin kMuxC   = Pin(PORTD, 8);  // net /MUX_ADDR_C: U11 C

// --- Power sensing
constexpr Pin kCc1       = Pin(PORTC, 0); // net /E1: USB-C CC1 through R42 10k, C10 100n at the pin
constexpr Pin kCc2       = Pin(PORTC, 1); // net /E4: USB-C CC2 through R50 10k, C13 100n at the pin
constexpr Pin kVbusSense = Pin(PORTA, 1); // net /VBUS_SENSE: R168 33k / R169 10k from VBUS, C149 100n: x 0.2326

// --- Buttons (10k pull-ups on the board, low = pressed)
constexpr Pin kSw1 = Pin(PORTC, 10); // net /SW_BOOT: SW1 by the USB-C. While held, Q1 also pulls BOOT0 high
constexpr Pin kSw2 = Pin(PORTC, 3);  // net /SW_tact: SW2 tap, on pad PC3_C (analog switch closed at reset: plain input)

// --- Sync jacks
constexpr Pin kClkIn  = Pin(PORTD, 12); // net /CLK_IN: from the J7 comparator through R36 1k, low = pulse
constexpr Pin kClkOut = Pin(PORTD, 13); // net /CLK_OUT: to U6 -> J6, high = pulse

// --- MIDI: USART1
// kMidiTx reaches the jack through 10R only: never drive it push-pull. Hardware::Init leaves it
// undriven; to add MIDI out, make it open-drain (GPIO_MODE_AF_OD).
constexpr Pin kMidiTx = Pin(PORTB, 6); // net /MIDI_TX: USART1_TX -> R1 10R -> J1
constexpr Pin kMidiRx = Pin(PORTB, 7); // net /MIDI_RX: USART1_RX <- U2 H11L1 (R6 270R pull-up)

// --- Faceplate: I2C1, MPR121 at 0x5A on J4 (R3/R4 2k2 pull-ups)
constexpr Pin kI2cScl = Pin(PORTB, 8); // net /I2C_SCL: I2C1_SCL -> J4 pin 4
constexpr Pin kI2cSda = Pin(PORTB, 9); // net /I2C_SDA: I2C1_SDA -> J4 pin 3

// --- Board ID: inputs with pull-up only, never outputs. Rev A reads PD3, PD1, PD0 = 1, 1, 0
constexpr Pin kBoardId0 = Pin(PORTD, 0); // net Net-(U1-PD0): R11 1k to GND = bit 0 low. NEVER drive (3.3 mA into R11)
constexpr Pin kBoardId1 = Pin(PORTD, 1); // net (open): bit 1, internal pull-up = 1
constexpr Pin kBoardId2 = Pin(PORTD, 3); // net (open): bit 2, internal pull-up = 1

// --- Status and debug
constexpr Pin kStatus = Pin(PORTC, 7); // net /STATUS: bare test pad TP24 (blink codes, read with a meter or scope)
constexpr Pin kSwo    = Pin(PORTB, 3); // net /SWO: TRACESWO -> J12 pin 8 (ST-Link)

// --- Used by libDaisy and the ROM loader, listed for the pin check. Don't configure these in the app
constexpr Pin kUsbDm = Pin(PORTA, 11); // net /USB_D-: OTG_FS_DM (U3 ESD, R146 100k pull-up for loader V9.0)
constexpr Pin kUsbDp = Pin(PORTA, 12); // net /USB_D+: OTG_FS_DP (U3 ESD)
constexpr Pin kSwdio = Pin(PORTA, 13); // net /SWDIO: J12 pin 4. Never reconfigure
constexpr Pin kSwclk = Pin(PORTA, 14); // net /SWCLK: J12 pin 6. Never reconfigure

// Rev A board ID (PD3 << 2 | PD1 << 1 | PD0)
constexpr uint8_t kBoardIdRevA = 0b110;

// VBUS divider: R169 / (R168 + R169) = 10k / 43k
constexpr float kVbusRatio = 10.f / 43.f;

} // namespace pins
} // namespace integrated
} // namespace synthux
