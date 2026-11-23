# Settings

Status: **draft, not implemented.** Agreed so far: 1–3 user scales, MIDI channel factory default
"all", the libDaisy fork gets an overridable FS product string, saved settings apply at once.

User settings that a web page reads and changes over USB, stored in the MCU's internal flash.
The transport is the shared USB transfer library (`lib/usb-transfer`, a submodule of
https://github.com/Synthux-Academy/usb-transfer, see its `docs/protocol.md`); this spec covers
what Audrey builds on it.

## What's stored

| Setting | Values | Factory | Restore |
|---|---|---|---|
| Scales | 1–3 scales of 6 MIDI notes each, 16..72 | the three built-in scales (below) | factory scales and default scale |
| Default scale | index of a defined scale | 1 (C dorian) | with the scales |
| MIDI channel | 0 = all, 1–16 | 0 (all) | factory channel |
| Default pressure sensitivity | 0 low, 1 mid, 2 high (`kPressureSensitivity`) | 1 (mid) | factory sensitivity |

"Restore defaults" resets all of them.

Factory scales, as in `CoreUI::kScales` today (plate 6 to plate 1, low to high):

| Slot | Scale | Notes | LED colour under plate 3 |
|---|---|---|---|
| 0 | C minor | 24 27 31 32 34 36 | amber `0xffc000` |
| 1 | C dorian | 24 27 31 33 36 41 | cyan `0x00ffff` |
| 2 | C mixolydian | 24 28 31 34 38 41 | orange `0xff5000` |

- A scale is 6 notes, one per note plate, from plate 6 (pad 5) to plate 1 (pad 0). Any order is
  allowed; the drone plays the plate-6 note (slot note 0), as now.
- Notes are 16..72, the engine's range, so octave 0 plays exactly what's entered; the octave
  plates fold out-of-range notes back as they do now.
- The colours belong to the slots, not to the scales: a user scale in slot 0 shows amber.
- Scale names aren't stored on the device; the web page may keep its own.

The defaults are the power-up state. Tap + plate 3 (next scale) and Tap + plate 5 (next
sensitivity) still change the current values while playing, and those changes aren't saved.

## How settings apply

- **Power-up:** `CoreUI::init()` takes the scales, the default scale, the default sensitivity and
  the MIDI channel from `Settings`.
- **Scales in the UI:** `kScales` stays as the factory table. `CoreUI` plays from a copy in RAM
  (`_scales`, `_scale_count`). Tap + plate 3 cycles through `_scale_count` slots; with one scale it
  does nothing. Its LED shows the slot colour.
- **A save from the web page** applies at once, in the main loop (where the transfer service runs
  and the plates are read, so there's no race with a touch):
  - New scale notes apply from the next touch; notes already sounding aren't changed, and a release
    still ends the note its touch started (`_pad_notes`).
  - If the default scale changed, or the current slot no longer exists, the current scale becomes
    the default one.
  - If the default sensitivity changed, the current sensitivity becomes it.
  - The drone, if on, keeps its note until it's restarted.
- **MIDI channel:** `CoreMIDI` drops channel messages (note on/off, CC, channel pressure) whose
  channel doesn't match; 0 lets all through. It applies to UART and USB MIDI. System messages
  (clock, SysEx) are never filtered. The channel is a byte read in `tick()` and written in the main
  loop.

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
bank 1 or ITCM: the audio keeps running during a save.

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

- **Read** (start-up): scan both sectors; the valid record (magic and CRC good, blob passes
  validation) with the highest sequence wins. None: factory settings, and nothing is written until
  the first save.
- **Write:** append to the active sector after its last used record. 2048 records fit in a sector.
- **Full sector:** write the record to the start of the other sector (erased beforehand), then
  erase the full one. A power cut at any point leaves at least one valid record: the old one until
  the new one is complete, then the new one.
- Each save (a SET or RESTORE request) is one record. The service replies after the record is
  written and read back. Erasing the old sector after a switch runs in the background, polled
  from the main loop, and doesn't delay the reply.
- After programming, the D-cache lines of the record are invalidated before it's read back.

### Blob

The same 32 bytes are stored and sent over USB:

```
 0  u8   layout version, 1
 1  u8   scale count, 1..3
 2  u8   default scale, 0..count-1
 3  u8   MIDI channel, 0 = all, 1..16
 4  u8   default pressure sensitivity, 0..2
 5  3    reserved, 0
 8  18   scales: 3 x 6 notes, slot 0 first, plate 6 first; slots >= count are 0
26  6    reserved, 0
```

A blob is valid when every field is in range and the reserved bytes are 0. An invalid blob
received over USB is rejected with `invalid_settings` and nothing changes. A layout version this
firmware doesn't know reads as no record (factory settings) at start-up.

## USB transfer

### Entering

As on Spotykach (see the usb-transfer `docs/protocol.md`): the web page sends the SysEx enter
request with signature `A` `U` over USB MIDI; `CoreMIDI` replies and the main loop switches the
internal port from MIDI to CDC and starts the service. After EXIT or the idle timeout it switches
back to MIDI.

- Only USB MIDI accepts the enter request; the reply has to go back over USB.
- Audrey keeps playing in transfer mode: audio, plates, knobs and UART MIDI work; USB MIDI doesn't.
- Not available in `DEBUG` builds: the log uses the same port.
- The port has to be called "Audrey III" for the web page to find it: the libDaisy fork's FS
  product string becomes overridable (`USBD_PRODUCT_STRING_FS`, the old "Daisy Seed Built In" as a
  weak default), and `main.cpp` sets it.

### Protocol

Magic `AU`, internal port (`Link::Port::internal`). Requests are a few dozen bytes, so there's no
chunking; the buffers are sized for a 64-byte payload.

| Command | Code | Request | Reply (after status u8, 3 reserved bytes) |
|---|---|---|---|
| HELLO | 0x01 | | protocol major u8 (1), minor u8 (0), 2 reserved, blob size u16 (32), firmware version: 16 bytes, NUL-padded ASCII |
| PING, EXIT | 0x02, 0x7F | as in the shared protocol | |
| GET | 0x10 | | current blob |
| GET_FACTORY | 0x11 | | factory blob |
| SET | 0x12 | blob | current blob, as stored |
| RESTORE | 0x13 | mask u8: bit 0 scales and default scale, bit 1 MIDI channel, bit 2 pressure; 0x07 all | current blob, as stored |

Device statuses, from the shared `kFirstDeviceStatus` (5):

| Status | Code | Meaning |
|---|---|---|
| `invalid_settings` | 5 | a SET blob failed validation, or a RESTORE mask is 0 or has unknown bits |
| `storage_error` | 6 | the record couldn't be written or didn't read back; the settings in use are the new ones, but they may not survive a power cycle |

The web page gets the factory values from GET_FACTORY rather than its own copy, so a firmware with
other factory scales needs no page update. It can tell "factory" from "user" by comparing blobs.

## Code layout (planned)

| File | Does |
|---|---|
| `src/settings.h/.cpp` | `Settings::Data` (the blob), validation, factory values, the record log in bank 2 |
| `src/hw/flash_store.h/.cpp` | bank-2 program/erase with the HAL, cache maintenance |
| `src/transfer/protocol.h` | Audrey's commands, statuses, `kMagic`, `kSysExSignature`, sizes |
| `src/transfer/service.h/.cpp` | `usb_transfer::Handler` for the commands above; calls back into the UI to apply |
| `src/ui/core.midi.cpp` | SysEx enter request, channel filter |
| `src/ui/core.ui.*` | `_scales`, `_scale_count`, `apply_settings()` |
| `tests/transfer/` | host harness and Node tests, as in usb-transfer and Spotykach |

## Open

- Firmware version string: there's no version constant yet. Proposed: `src/version.h` with
  `kFirmwareVersion`, set by hand per release.
- Web page and its JS package (`audrey-transfer`, on `@synthuxacademy/usb-transfer`): a later step.
