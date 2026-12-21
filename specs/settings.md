# Settings

Status: firmware side and web page implemented and tested on the host (`tests/run.sh`); not yet
tried on the board. The page is [web.md](web.md).

User settings that a web page reads and changes over USB, stored in the MCU's internal flash.
The transport is the shared USB transfer library (`lib/usb-transfer`, a submodule of
https://github.com/Synthux-Academy/usb-transfer, see its `docs/protocol.md`); this spec covers
what Audrey builds on it.

## What's stored

**Modes.** 1 to 3 modes, each a preset of the musical settings, for different parts of a
performance or different tracks. Tap + plate 6 switches to the next one; the factory settings
have one mode. MIDI channel, clock sync and the pitch bend range are global: the rig around
Audrey doesn't change between tracks.

| Setting | In | Values | Factory |
|---|---|---|---|
| Modes | global | 1–3 | 1 |
| Current mode | global | the mode playing; Audrey starts in it | 0 |
| MIDI channel | global | 0 = all, 1–16 | `kMIDIChannel` (all) |
| MIDI clock sync | global | off, on | `kUseMIDIClockWhenAvailable` (on) |
| Pitch bend range | global | 0–12 semitones either way (`kMaxBendRange`); 0 ignores the wheel | 2 (`kDefaultBendRange`) |
| Scales | each mode | 1–3 scales of 6 MIDI notes each, 16..72 | the three built-in scales (below) |
| Default scale | each mode | the scale the mode starts with | 0 (C minor pentatonic) |
| Pressure sensitivity | each mode | 0 low, 1 mid, 2 high (`kPressureSensitivity`) | 1 (mid) |
| Body tracking | each mode | off, on | on |
| Input ducking | each mode | off, on | off |
| Pump size | each mode | how often auto pump ducks: 0 every bar, 1 every 1/2, 2 every 1/4 (`kPumpQuarters` 4, 2, 1 quarters; set from the page, changed live with MIDI CC 26) | 0 (1 bar) |

The factory MIDI values are the constants in [src/config.h](../src/config.h), which stay as the
factory defaults; the code reads the settings instead of them. There's no restore command: the web
page sets factory values from GET_FACTORY and saves them like any edit.

Mode colours, on plate 6's LED while Tap is held and on the page's tabs (`kModeColors`): mode 1
white `0xffffff`, mode 2 red `0xff0000`, mode 3 yellow `0xffc000`. Like the scale slots, the colours
belong to the places: removing mode 1 makes mode 2 the white one.

Factory scales, `Settings::kFactoryScales` (plate 6 to plate 1, low to high):

| Slot | Scale | Notes | LED colour under plate 3 |
|---|---|---|---|
| 0 | C minor pentatonic | 24 27 29 31 34 36 | white `0xffffff` |
| 1 | C kumoi: minor 3rd, major 6th, the dorian colour | 24 26 27 31 33 36 | red `0xff0000` |
| 2 | C dominant pentatonic: major 3rd, minor 7th, the mixolydian colour | 24 26 28 31 34 36 | yellow `0xffc000` |

They have the shape the web page's editor writes (root C1–B1, four steps, the octave root), so
factory scales are scales it can edit. The firmware itself takes any 6 notes in range.

- A scale is 6 notes, one per note plate, from plate 6 (pad 5) to plate 1 (pad 0). Any order is
  allowed; the drone plays the plate-6 note (slot note 0), as now.
- Notes are 16..72, the engine's range, so octave 0 plays exactly what's entered; the octave
  plates fold out-of-range notes back as they do now.
- The colours belong to the slots, not to the scales: a user scale in slot 0 shows white.
- Scale names aren't stored on the device; the web page may keep its own.

A mode's values are what Audrey loads when it switches to the mode (or starts in it). Tap + plate
3 (next scale), Tap + plate 5 (next sensitivity), Tap + plate 1 (body tracking), Tap + input
knob (input ducking) and MIDI CCs (body tracking, input ducking, pump size, see
[ui/controls.md](ui/controls.md#midi)) change the current values while playing; those changes
aren't saved, and switching modes drops them. MIDI CC 88 switches modes like Tap + plate 6.

## How settings apply

- **Power-up:** `AppImpl::init()` reads the settings before `CoreUI::init()`, which takes the
  MIDI channel, clock sync and pitch bend range, and loads the current mode (`CoreUI::_load_settings`,
  `_load_mode`): its scales, default scale, sensitivity, body tracking, input ducking and pump size.
- **Tap + plate 6** (`CoreUI::_next_mode`): with more than one mode, the next one (back to the first
  after the last) via `Settings::set_current_mode`, then `_load_mode`. Notes already sounding keep
  their pitch; the drone keeps its note. The last mode switched to is stored 3 s after
  the switch (`kModeSaveDelayMs`), so stepping through the modes writes one record; see [Storage](#mode-switches).
  While Tap is held, plate 6's LED shows the current mode's colour.
- **Scales in the UI:** `CoreUI` plays from a copy in RAM (`_scales`, `_scale_count`). Tap + plate 3
  cycles through `_scale_count` slots; with one scale it does nothing. Its LED shows the slot
  colour (`kScaleColors`).
- **A save from the web page** applies at once (`CoreUI::apply_settings`, called by the service),
  in the main loop, where the plates are read too, so there's no race with a touch:
  - The mode playing stays Audrey's: the page's `current mode` is ignored (Tap + plate 6 may have
    switched since the page read it). Only if the page removed modes so the index no longer
    exists does it move to the last mode left, and that mode is loaded.
  - In the mode playing: new scale notes apply from the next touch; notes already sounding aren't
    changed, and a release still ends the note its touch started (`_pad_notes`). If the default
    scale changed, or the current slot no longer exists, the current scale becomes the default
    one. If the sensitivity, body tracking or input ducking changed, the current one becomes it.
  - Other modes take effect when Audrey switches to them.
  - The drone, if on, keeps its note until it's restarted.
- **MIDI channel:** `CoreMIDI::_is_processable` drops channel messages (note on/off, CC, channel
  pressure) whose channel doesn't match; 0 (all) lets everything through. It applies to UART and
  USB MIDI. System messages (real-time and system common, so clock and SysEx) always pass, or the
  web page couldn't enter transfer mode with a channel set. The setting's 1–16 is compared with
  libDaisy's 0-based `event.channel`. config.h's `kMIDIChannel` (0-based, `kMIDIChannelAll` = 0xff)
  is only the factory value. The channel is a byte (`CoreMIDI::set_channel`) read in `tick()` and
  written in the main loop.
- **MIDI clock sync** (`CoreUI::_use_midi_clock`, read in `tick()`): when on, a MIDI timing clock
  switches Core to the external clock (`Core::set_external_clock(true)`) and restarts the 150 ms
  timer; when the clock stops for 150 ms, the main loop switches back to the internal clock. When
  off, the clock messages are ignored. Turning it off while synced needs nothing more: the timer
  runs out and the internal clock takes over within 150 ms.
- **Pitch bend range** (`CoreUI::_bend_range`, read in `tick()`): the wheel's travel maps to ± this
  many semitones ([ui/controls.md](ui/controls.md#midi)). A save that changes it re-applies the
  wheel's last value at once, so a wheel held off centre moves to the new range.

## Storage

### Where

Internal flash bank 2, where the only other user is the auto-sleep setting (sector 2, 0x08140000,
[auto-sleep.md](auto-sleep.md)):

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
record, 96 bytes (three flash words), little-endian
 0  u32  magic 'AUST' (0x54535541)
 4  u32  sequence, +1 per save
 8  80   settings blob (below)
88  4    reserved, 0
92  u32  CRC-32 of bytes 0..91
```

- **Read** (start-up, `Settings::read`): scan both sectors; the valid record (magic and CRC good,
  blob passes validation) with the highest sequence wins, and its sector is the active one. None:
  factory settings, and nothing is written until the first save. Anything in the other sector
  (old records, a torn erase) marks it for an erase, run in the background.
- **Write:** append to the active sector after its last used slot. A slot that isn't blank,
  readable or not, is never reused. 1365 records fit in a sector (the last 32 bytes stay unused).
- **Full sector:** write the record to the start of the other sector (erased beforehand), then
  erase the full one in the background. A power cut at any point leaves at least one valid record:
  the old one until the new one is complete, then the new one.
- Each save (a SET request, or a mode switch) is one record. It's read back and compared. A SET
  is answered after that; `Settings::process()` (main loop) runs the background erase and stores
  mode switches.
- **Wear:** each sector is erased once per 2730 saves (1365 per sector, two sectors in turn). At
  ST's 10,000 erase cycles per sector that's about 27 million saves.

### Mode switches

`Settings::set_current_mode()` changes the mode in RAM at once and marks it pending.
`Settings::process()` writes it as a record (`save()` of the whole settings) once the mode hasn't
changed for `kModeSaveDelayMs` (3 s), and only when no erase is running and the target sector
needs none, so it never blocks the main loop. A failed write is tried again 3 s later. A SET
from the page carries the pending mode, so it clears it. A power cut before the record is written
brings the mode before back at the next start.

### Blob

The same 80 bytes are stored and sent over USB (layout 3). Layout 2, the same with byte 5
reserved, still reads, with the default bend range, so records stored by older firmware keep their
settings and an older page's SET still takes. Any other layout reads as no record, so factory
settings, at start-up:

```
 0  u8   layout version, 3 (2 still reads, see above)
 1  u8   mode count, 1..3
 2  u8   current mode, 0..count-1
 3  u8   MIDI channel, 0 = all, 1..16
 4  u8   MIDI clock sync, 0 off, 1 on
 5  u8   pitch bend range, 0..12 semitones (reserved in layout 2: must be 0, reads as 2)
 6  2    reserved, 0
 8  24   mode 0
32  24   mode 1 (0 if count < 2)
56  24   mode 2 (0 if count < 3)

mode, 24 bytes:
 0  u8   scale count, 1..3
 1  u8   default scale, 0..count-1
 2  u8   pressure sensitivity, 0..2
 3  u8   body tracking, 0 off, 1 on
 4  u8   input ducking, 0 off, 1 on
 5  u8   pump size, 0 1 bar, 1 1/2, 2 1/4 (reserved before 2.1, so older records read as 1 bar)
 6  18   scales: 3 x 6 notes, slot 0 first, plate 6 first; slots >= count are 0
```

A blob is valid when every field is in range and the reserved and unused bytes are 0. An invalid
blob received over USB is rejected with `invalid_settings` and nothing changes.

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

Protocol 2.2 (2.0: modes; 2.1: the mode's pump size in its reserved byte; 2.2: the pitch bend
range, layout 3; 1.x had one set of settings and RESTORE, never released). A 2.0 firmware rejects
a blob with a pump size other than 1 bar, and a 2.1 firmware any layout 3 blob
(`invalid_settings`); a 2.2 firmware takes a layout 2 blob, with the default bend range. Magic `AU`,
internal port (`Link::Port::internal`). Requests are under 100 bytes, so there's no chunking; the
buffers are sized for a 128-byte payload.

| Command | Code | Request | Reply |
|---|---|---|---|
| HELLO | 0x01 | | status, protocol major (2), minor (2), reserved, blob size u16 (80), 2 reserved, firmware version `kVersion` (config.h): 16 bytes NUL-padded ASCII; 24 bytes |
| PING, EXIT | 0x02, 0x7F | as in the shared protocol | |
| GET | 0x10 | | status, 3 reserved, current blob |
| GET_FACTORY | 0x11 | | status, 3 reserved, factory blob |
| SET | 0x12 | blob; its current mode is ignored | status, 3 reserved, the blob in use (with Audrey's current mode) |

HELLO follows the shared convention (major and minor right after the status). The other replies
put the blob at offset 4, as the shared protocol aligns data.

Device statuses, from the shared `kFirstDeviceStatus` (5):

| Status | Code | Meaning |
|---|---|---|
| `invalid_settings` | 5 | a SET blob isn't 80 bytes or fails validation; nothing changes |
| `storage_error` | 6 | the record couldn't be written or didn't read back; the settings in use are the new ones (the reply carries them), but they may not survive a power cycle |

The web page gets the factory values from GET_FACTORY rather than its own copy, so a firmware with
other factory scales needs no page update. It can tell "factory" from "user" by comparing blobs.

## Code layout

| File | Does |
|---|---|
| [src/settings.h/.cpp](../src/settings.h) | `Settings::Data` and `Settings::Mode` (the blob), validation, factory values, the record log, stored mode switches; no hardware, the flash comes in as `Settings::Flash` |
| [src/hw/settings.flash.h/.cpp](../src/hw/settings.flash.h) | `SettingsFlash`: bank 2 by register, guarded reads, `BusFault_Handler` |
| [src/transfer/protocol.h](../src/transfer/protocol.h) | Audrey's commands, statuses, `kMagic`, `kSysExSignature`, sizes |
| [src/transfer/service.h/.cpp](../src/transfer/service.h) | `usb_transfer::Handler` for the commands above; calls back to apply; no hardware |
| [src/transfer/usb.transfer.h/.cpp](../src/transfer/usb.transfer.h) | entering and leaving transfer mode |
| `src/ui/core.midi.*` | SysEx enter request, channel filter, USB MIDI off in transfer mode |
| `src/ui/core.ui.*` | `_scales`, `_scale_count`, `_use_midi_clock`, `_load_settings()`, `_load_mode()`, `_next_mode()`, `apply_settings()`, `kModeColors` |
| `src/hw/hardware.*` | `StartUsbMidi()`, `StopUsbMidi()` |
| `lib/usb-transfer` | submodule: frames, CRC, `Server`, `Link`, the JS client |

## Tests

`tests/run.sh` (C++17 compiler, Node 20+, the `lib/usb-transfer` submodule):

- `settings.test.cpp`: the blob and the record log on `RamFlash` (`tests/ram_flash.h`), which
  throws on flash misuse (programming a word twice, touching the bank during an erase) and
  simulates power cuts mid-word (the word fails ECC), mid-erase, failed program, erase and
  read-back, and sector switches; mode switches stored once, after an erase, lost to a power cut,
  carried by a save.
- `transfer.test.mjs`: `tests/harness.cpp` (the service and settings on RAM flash, persisted to a
  file between runs as a power cycle) against `lib/usb-transfer/js` over a fake serial port:
  HELLO, GET, GET_FACTORY, SET with three modes, SET keeping Audrey's mode (the harness switches
  modes with `SWITCH_MODE`), a stored mode switch, rejections, RESTORE gone, storage errors, 1400
  saves. `audrey-transfer.test.mjs`: the page's package against the same harness.

Not covered on the host: `SettingsFlash` and the bus fault path, `USBTransfer`, `CoreMIDI` and
`CoreUI::apply_settings` and the mode switching in the UI. To check on the board: a save survives a
power cycle; Tap + plate 6 with 1, 2 and 3 modes, and Audrey starting in the last one; Tap + plate
3 with 1 and 2 scales; the channel filter; transfer mode entered and left while playing.

