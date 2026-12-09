# Web: Audrey Manager

`web/index.html`, a single page that edits Audrey's settings over USB from a Chromium-based
browser (Web MIDI to switch Audrey into transfer mode, Web Serial to talk to it). The protocol and
the firmware side are in [settings.md](settings.md).

## Files

| File | Does |
|---|---|
| [web/index.html](../web/index.html) | the page: scales editor, settings, saving |
| [web/audrey-transfer/index.js](../web/audrey-transfer/index.js) | Audrey's host package: `AudreyLink` (`getSettings`, `getFactory`, `setSettings`, `restore`), the settings blob, `TEMPLATES` and the scale helpers |
| `web/usb-transfer` | symlink to `lib/usb-transfer/js`: the shared client (`index.js`) |
| `web/icon.svg` | tab icon |

The page imports `audrey-transfer` by path; `audrey-transfer` imports
`@synthuxacademy/usb-transfer` by name, which the page's import map points to
`usb-transfer/index.js`. No build step.

Run it locally through a web server (modules don't load from `file://`):

```sh
python3 -m http.server -d web 8000   # then http://localhost:8000
```

To publish it (e.g. GitHub Pages), copy `lib/usb-transfer/js` over the `web/usb-transfer` symlink
first, as Spotykach's `pages.yml` does.

## Looks like Spotykach Manager

The generic styles (colours in light and dark, header, status, buttons, banners, info bar,
sections, settings grid, segmented control) and the connection flow (`createManager` in the
page: Connect / Authorise / Disconnect, status, banners, "Copy diagnostics") are copies of
Spotykach Manager's (Spotykach `web/index.html`), so the two pages look and behave the same.
They're copies, not shared code: a change to one page's look or connection flow isn't in the
other until it's copied over. The scale cards and the settings grid's third column (the per-row
"Factory" link) are Audrey's own.

## Modes

No heading: the tabs come first, with a hint right below them (Tap + Mode, the Mode plate being
plate 6). One tab per mode (1–3), marked in the mode's LED colour (`MODE_COLORS`, the firmware's
`kModeColors`: white, red, yellow). The tab shows that mode's scales and its Playing settings
(pressure, pump, body tracking, input ducking); the MIDI section below is global.

- The page opens on the mode Audrey plays (`currentMode` as read when connecting).
- **+ Add mode** adds a copy of the mode shown, after the last one, and shows it.
- **✕** on the shown tab removes that mode (not the last one); the ones after it move down and
  take the colours of their new places, as on Audrey. Revert brings it back.
- Saving never switches Audrey's mode: the firmware ignores the page's `currentMode` (see
  [settings.md](settings.md#how-settings-apply)).

## Scales editor

One card per scale (1–3) of the mode shown, in slot order, edged with the slot's LED colour
(`SLOT_COLORS`, the firmware's `kScaleColors`).

- **Shape:** the root, four steps, the octave root: 6 notes for plates 6 to 1, left to right.
- **Root:** plate 6's select, C to B. The editor writes roots C1–B1 (MIDI 24–35,
  `ROOT_BASE`), so the top note is at most B2 (47), well inside the engine's 16–72.
- **Steps:** plates 5–2, each an interval above the root (m2 … M7). A step already used by
  another one is disabled in the list; picking a value past a neighbour re-sorts the steps, so
  they always rise.
- **Octave root:** plate 1, always root + 12, shown, not editable.
- **Template:** the pentatonic templates (`TEMPLATES`, the four steps of each) fill the steps and
  keep the root. Steps that match no template show "Custom". The firmware's factory scales are
  the first three templates on C: minor pentatonic (default), kumoi, dominant pentatonic.
- **A scale without this shape** (only possible if something other than this page wrote it):
  shown as its notes, with only the template picker, which replaces it.
- **Default:** one radio per card (`defaultScale`), the scale the mode starts with. **✕** removes
  a card (not the last one); the Default mark stays on its scale, or moves to the one before.
  **+ Add scale** adds the factory scale of that slot.

## Settings

Playing, per mode: pressure (Low / Mid / High), pump (1 bar / 1/2 / 1/4), body tracking and
input ducking (on / off).
MIDI, global: channel (All, 1–16), pitch bend range (Off, ±1–±12 semitones), clock (follow / not).

## Saving

- Edits stay on the page until **Save to Audrey** (one SET); **Revert** drops them. Save and
  Revert are enabled only with unsaved changes ("Unsaved changes." next to them).
- **Factory** on a Playing row and next to the Scales heading sets that value in the mode shown to
  the factory mode's (from GET_FACTORY); on a MIDI row, the global value. **All factory settings**
  sets everything to the factory settings, one mode. All on the page only: like any edit, they
  reach Audrey only with Save, and Revert takes them back.
- Audrey applies saved settings at once and keeps playing throughout. If it couldn't write its
  flash (`stored: false`), the page says the settings may be gone after a power cycle.
- **Disconnect** (Audrey leaves transfer mode, USB MIDI comes back) with unsaved changes asks
  first; closing the page disconnects too.

## Tests

`tests/run.sh` runs `tests/audrey-transfer.test.mjs`: the scale helpers and templates, the blob,
and the package against the firmware's service built for the host (`tests/harness.cpp`): factory
is one mode with the first three templates, edited modes survive a power cycle, a save keeps
Audrey's mode, a flash write failure. The page itself was checked in headless Chrome against an in-page fake Audrey (no
test in the repository yet).
