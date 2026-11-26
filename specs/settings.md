# Settings

Status: firmware side and web page implemented and tested on the host (`tests/run.sh`); not yet
tried on the board. The page is [web.md](web.md).

User settings that a web page reads and changes over USB, stored in the MCU's internal flash.
The transport is the shared USB transfer library (`lib/usb-transfer`, a submodule of
https://github.com/Synthux-Academy/usb-transfer, see its `docs/protocol.md`); this spec covers
what Audrey builds on it.

## What's stored

| Setting | Values | Factory | Restore |
|---|---|---|---|
| Scales | 1–3 scales of 6 MIDI notes each, 16..72 | the three built-in scales (below) | factory scales and default scale |
| Default scale | index of a defined scale | 0 (C minor pentatonic) | with the scales |
| MIDI channel | 0 = all, 1–16 | `kMIDIChannel` (all) | factory channel |
| MIDI clock sync | off, on | `kUseMIDIClockWhenAvailable` (on) | factory clock sync |
| Default pressure sensitivity | 0 low, 1 mid, 2 high (`kPressureSensitivity`) | 1 (mid) | factory sensitivity |
| Body tracking at power-up (protocol 1.1) | off, on | off | factory body tracking |
| Input ducking at power-up (protocol 1.1) | off, on | off | factory input ducking |

"Restore defaults" resets all of them. The factory MIDI values are the constants in
[src/config.h](../src/config.h), which stay as the factory defaults; the code reads the settings
instead of them.

Factory scales, `Settings::kFactoryScales` (plate 6 to plate 1, low to high):

| Slot | Scale | Notes | LED colour under plate 3 |
|---|---|---|---|
| 0 | C minor pentatonic | 24 27 29 31 34 36 | amber `0xffc000` |
| 1 | C kumoi: minor 3rd, major 6th, the dorian colour | 24 26 27 31 33 36 | cyan `0x00ffff` |
| 2 | C dominant pentatonic: major 3rd, minor 7th, the mixolydian colour | 24 26 28 31 34 36 | orange `0xff5000` |

They have the shape the web page's editor writes (root C1–B1, four steps, the octave root), so
"restore factory" gives scales it can edit. The firmware itself takes any 6 notes in range.

- A scale is 6 notes, one per note plate, from plate 6 (pad 5) to plate 1 (pad 0). Any order is
  allowed; the drone plays the plate-6 note (slot note 0), as now.
- Notes are 16..72, the engine's range, so octave 0 plays exactly what's entered; the octave
  plates fold out-of-range notes back as they do now.
- The colours belong to the slots, not to the scales: a user scale in slot 0 shows amber.
- Scale names aren't stored on the device; the web page may keep its own.

The defaults are the power-up state. Tap + plate 3 (next scale), Tap + plate 5 (next
sensitivity), Tap + body knob (body tracking) and Tap + input knob (input ducking) still change
the current values while playing, and those changes aren't saved.

## How settings apply

- **Power-up:** `AppImpl::init()` reads the settings before `CoreUI::init()`, which takes the
  scales, the default scale, the default sensitivity, the MIDI channel and clock sync from them
  (`CoreUI::_load_settings`).
- **Scales in the UI:** `CoreUI` plays from a copy in RAM (`_scales`, `_scale_count`). Tap + plate 3
  cycles through `_scale_count` slots; with one scale it does nothing. Its LED shows the slot
  colour (`kScaleColors`).
- **A save from the web page** applies at once (`CoreUI::apply_settings`, called by the service),
  in the main loop, where the plates are read too, so there's no race with a touch:
  - New scale notes apply from the next touch; notes already sounding aren't changed, and a release
    still ends the note its touch started (`_pad_notes`).
  - If the default scale changed, or the current slot no longer exists, the current scale becomes
    the default one.
  - If the default sensitivity changed, the current sensitivity becomes it. The same for body
    tracking and input ducking.
  - The drone, if on, keeps its note until it's restarted.
- **MIDI channel:** `CoreMIDI::_is_processable` drops channel messages (note on/off, CC, channel
  pressure) whose channel doesn't match; 0 (all) lets everything through. It applies to UART and
  USB MIDI. System messages (real-time and system common, so clock and SysEx) always pass, or the
  web page couldn't enter transfer mode with a channel set. The setting's 1–16 is compared with
  libDaisy's 0-based `event.channel`. config.h's `kMIDIChannel` (0-based, `kMIDIChannelAll` = 0xff)
  is only the factory value. The channel is a byte (`CoreMIDI::set_channel`) read in `tick()` and
  written in the main loop.
- **MIDI clock sync** (`CoreUI::_clock_sync`, read in `tick()`): when on, a MIDI timing clock
  switches Core to the external clock (`Core::set_external_clock(true)`) and restarts the 150 ms
  timer; when the clock stops for 150 ms, the main loop switches back to the internal clock. When
  off, the clock messages are ignored. Turning it off while synced needs nothing more: the timer
  runs out and the internal clock takes over within 150 ms.

## Storage

### Where

Internal flash bank 2, which nothing else uses:

- The app is linked into bank 1 from 0x08020000 to 0x08100000 (`src/hw/core/core.lds`); the Audrey
  bootloader (`DaisyBootloader/audrey`, `boot_layout.h`) only erases bank 1 sectors 1–7.
- Settings use bank 2 sectors 0 and 1: 0x08100000 and 0x08120000, 128 KB each.
- A full chip erase (ST-Link, or a ROM-DFU mass erase) wipes them; the device then starts with
  factory settings. Flashing the bootloader with `make program-boot` erases only the sector it
  writes.

Bank 2 has its own read/write path, so writing or erasing it doesn't stall code running from
bank 1 or ITCM: the audio keeps running during a save. Reading bank 2 while it erases does stall,
and programming it then isn't possible, so `Settings` never touches it during an erase: a save
waits for a running erase first (at most a few seconds, and only right after a sector switch or
a start-up clean-up).

`SettingsFlash` ([src/hw/settings.flash.cpp](../src/hw/settings.flash.cpp)) works by register, as
the bootloader does: libdaisy.a is built for the single-bank STM32H750, whose HAL has no bank 2.
x32 parallelism (`PSIZE` 10), valid over the whole 3.3 V supply range.

**Torn words.** A flash word whose programming is cut by a power loss can fail ECC, and reading it
raises a bus fault. Unhandled, that would hang the instrument at every start-up, and reflashing
wouldn't help since nothing erases bank 2. So reads are guarded: `SettingsFlash::read()` enables
the BusFault exception only around its loads, and `BusFault_Handler` (same file) marks the read
failed, clears the fault and the flash ECC flags, and resumes after the faulting load. The
record reads as unreadable and is skipped. Any other bus fault goes on to
`Integrated_FaultHandler` (outputs off, then halt), as before. For this the BusFault slot of the
vector table in `src/hw/core/startup_core.c` points to `BusFault_Handler`, whose weak default is
`Integrated_FaultHandler`. D-cache lines are invalidated before every read and after every
program and erase.

### Record log

Flash is written in 32-byte flash words, each only once between erases, and a sector erase takes
about 1–2 s. So saves append records instead of rewriting in place:

```
record, 64 bytes (two flash words), little-endian
 0  u32  magic 'AUST' (0x54535541)
 4  u32  sequence, +1 per save
 8  32   settings blob (below)
40  20   reserved, 0
60  u32  CRC-32 of bytes 0..59
```

- **Read** (start-up, `Settings::read`): scan both sectors; the valid record (magic and CRC good,
  blob passes validation) with the highest sequence wins, and its sector is the active one. None:
  factory settings, and nothing is written until the first save. Anything in the other sector
  (old records, a torn erase) marks it for an erase, run in the background.
- **Write:** append to the active sector after its last used slot. A slot that isn't blank,
  readable or not, is never reused. 2048 records fit in a sector.
- **Full sector:** write the record to the start of the other sector (erased beforehand), then
  erase the full one in the background. A power cut at any point leaves at least one valid record:
  the old one until the new one is complete, then the new one.
- Each save (a SET or RESTORE request) is one record. It's read back and compared before the
  reply. `Settings::process()` (main loop) runs the background erase.

### Blob

The same 32 bytes are stored and sent over USB:

```
 0  u8   layout version, 1
 1  u8   scale count, 1..3
 2  u8   default scale, 0..count-1
 3  u8   MIDI channel, 0 = all, 1..16
 4  u8   default pressure sensitivity, 0..2
 5  u8   MIDI clock sync, 0 off, 1 on
 6  u8   body tracking at power-up, 0 off, 1 on (protocol 1.1)
 7  u8   input ducking at power-up, 0 off, 1 on (protocol 1.1)
 8  18   scales: 3 x 6 notes, slot 0 first, plate 6 first; slots >= count are 0
26  6    reserved, 0
```

Protocol 1.1 added bytes 6 and 7, reserved and 0 in 1.0. 0 is "off", their factory value, so a
record stored by 1.0 firmware reads the same under 1.1, and the blob's layout version stays 1. A
host must check HELLO's minor version: 1.0 firmware rejects a blob with either byte set.

A blob is valid when every field is in range and the reserved bytes are 0. An invalid blob
received over USB is rejected with `invalid_settings` and nothing changes. A layout version this
firmware doesn't know reads as no record (factory settings) at start-up.

## USB transfer

### Entering

As on Spotykach (see the usb-transfer `docs/protocol.md`), in `USBTransfer`
([src/transfer/usb.transfer.cpp](../src/transfer/usb.transfer.cpp)), main loop:

1. The web page sends the SysEx enter request with signature `A` `U` over USB MIDI. `CoreMIDI`
   (in `tick()`) sets a flag.
2. `USBTransfer::process()` takes it, queues the reply (status 0), which `CoreMIDI` sends from
   the next tick, waits up to 100 ms for it to leave, then 150 ms more so the page can close its
   MIDI ports.
3. `CoreMIDI::set_usb_enabled(false)`: the tick leaves USB MIDI alone from here on (it interrupts
   the main loop, never runs alongside it). `Hardware::StopUsbMidi()`, 200 ms so the host sees
   the disconnect, `Service::begin()` (CDC on the internal port), then
   `core_board::UsbInternalNoVbus()`, which every `UsbHandle::Init` of that port needs.
4. After EXIT, or 10 s without a frame (60 s before the first), `Service::end()`, 200 ms,
   `Hardware::StartUsbMidi()`, and USB MIDI is back on.

The waits block the main loop (plates, LEDs) for about 0.35 s on the way in and 0.2 s on the way
out.

- Only USB MIDI accepts the enter request; the reply has to go back over USB.
- Audrey keeps playing in transfer mode: audio, plates, knobs and UART MIDI work; USB MIDI doesn't.
- Not available in `DEBUG` builds: the log uses the same port.
- The port is called "Audrey III", which the web page looks for: `main.cpp` sets
  `USBD_PRODUCT_STRING_FS`, an extern in the libDaisy fork since `0b4763b` (no default, so every
  app on that fork must define it).

### Protocol

Magic `AU`, internal port (`Link::Port::internal`). Requests are a few dozen bytes, so there's no
chunking; the buffers are sized for a 64-byte payload.

| Command | Code | Request | Reply |
|---|---|---|---|
| HELLO | 0x01 | | status, protocol major (1), minor (1), reserved, blob size u16 (32), 2 reserved, firmware version `kVersion` (config.h): 16 bytes NUL-padded ASCII; 24 bytes |
| PING, EXIT | 0x02, 0x7F | as in the shared protocol | |
| GET | 0x10 | | status, 3 reserved, current blob |
| GET_FACTORY | 0x11 | | status, 3 reserved, factory blob |
| SET | 0x12 | blob | status, 3 reserved, the blob in use |
| RESTORE | 0x13 | mask u8: bit 0 scales and default scale, bit 1 MIDI channel, bit 2 pressure, bit 3 MIDI clock sync, bit 4 body tracking, bit 5 input ducking (bits 4–5 from protocol 1.1); 0x3F all | status, 3 reserved, the blob in use |

HELLO follows the shared convention (major and minor right after the status). The other replies
put the blob at offset 4, as the shared protocol aligns data.

Device statuses, from the shared `kFirstDeviceStatus` (5):

| Status | Code | Meaning |
|---|---|---|
| `invalid_settings` | 5 | a SET blob isn't 32 bytes or fails validation, or a RESTORE mask is 0 or has unknown bits; nothing changes |
| `storage_error` | 6 | the record couldn't be written or didn't read back; the settings in use are the new ones (the reply carries them), but they may not survive a power cycle |

A RESTORE with a payload other than one byte gets `BAD_ARG`.

The web page gets the factory values from GET_FACTORY rather than its own copy, so a firmware with
other factory scales needs no page update. It can tell "factory" from "user" by comparing blobs.

## Code layout

| File | Does |
|---|---|
| [src/settings.h/.cpp](../src/settings.h) | `Settings::Data` (the blob), validation, factory values, the record log; no hardware, the flash comes in as `Settings::Flash` |
| [src/hw/settings.flash.h/.cpp](../src/hw/settings.flash.h) | `SettingsFlash`: bank 2 by register, guarded reads, `BusFault_Handler` |
| [src/transfer/protocol.h](../src/transfer/protocol.h) | Audrey's commands, statuses, `kMagic`, `kSysExSignature`, sizes |
| [src/transfer/service.h/.cpp](../src/transfer/service.h) | `usb_transfer::Handler` for the commands above; calls back to apply; no hardware |
| [src/transfer/usb.transfer.h/.cpp](../src/transfer/usb.transfer.h) | entering and leaving transfer mode |
| `src/ui/core.midi.*` | SysEx enter request, channel filter, USB MIDI off in transfer mode |
| `src/ui/core.ui.*` | `_scales`, `_scale_count`, `_clock_sync`, `_load_settings()`, `apply_settings()` |
| `src/hw/hardware.*` | `StartUsbMidi()`, `StopUsbMidi()` |
| `lib/usb-transfer` | submodule: frames, CRC, `Server`, `Link`, the JS client |

## Tests

`tests/run.sh` (C++17 compiler, Node 20+, the `lib/usb-transfer` submodule):

- `settings.test.cpp`: the blob and the record log on `RamFlash` (`tests/ram_flash.h`), which
  throws on flash misuse (programming a word twice, touching the bank during an erase) and
  simulates power cuts mid-word (the word fails ECC), mid-erase, failed program, erase and
  read-back, and sector switches.
- `transfer.test.mjs`: `tests/harness.cpp` (the service and settings on RAM flash, persisted to a
  file between runs as a power cycle) against `lib/usb-transfer/js` over a fake serial port:
  HELLO, GET, GET_FACTORY, SET, RESTORE, rejections, storage errors, 2100 saves.

Not covered on the host: `SettingsFlash` and the bus fault path, `USBTransfer`, `CoreMIDI` and
`CoreUI::apply_settings`. To check on the board: a save survives a power cycle; Tap + plate 3
with 1 and 2 scales; the channel filter; transfer mode entered and left while playing.

