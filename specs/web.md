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

## Scales editor

One card per scale (1–3), in slot order, edged with the slot's LED colour (`SLOT_COLORS`, the
firmware's `kScaleColors`).

- **Shape:** the root, four steps, the octave root: 6 notes for plates 6 to 1, left to right.
- **Root:** plate 6's select, C to B. The editor writes roots C1–B1 (MIDI 24–35,
  `ROOT_BASE`), so the top note is at most B2 (47), well inside the engine's 16–72.
- **Steps:** plates 5–2, each an interval above the root (m2 … M7). A step already used by
  another one is disabled in the list; picking a value past a neighbour re-sorts the steps, so
  they always rise.
- **Octave root:** plate 1, always root + 12, shown, not editable.
- **Template:** the pentatonic templates (`TEMPLATES`, the four steps of each) fill the steps and
  keep the root. Steps that match no template show "Custom". The firmware's factory scales are
  the first three templates on C: minor pentatonic (power-up), kumoi, dominant pentatonic.
- **A scale without this shape** (only possible if something other than this page wrote it):
  shown as its notes, with only the template picker, which replaces it.
- **Power-up:** one radio per card (`defaultScale`). **✕** removes a card (not the last one);
  the power-up mark stays on its scale, or moves to the one before. **+ Add scale** adds the
  factory scale of that slot.

## Settings

Pressure at power-up (Low / Mid / High), MIDI channel (All, 1–16), MIDI clock (follow / not),
body tracking at power-up and input ducking at power-up (on / off). The last two need protocol 1.1
(HELLO's minor version): with 1.0 firmware their rows are hidden and they stay off.

## Saving

- Edits stay on the page until **Save to Audrey** (one SET); **Revert** drops them. Save and
  Revert are enabled only with unsaved changes ("Unsaved changes." next to them).
- **Factory** on a settings row and next to the Scales heading sets that group to the factory
  values (from GET_FACTORY) on the page only, keeping the other edits; **All factory settings**
  sets every group. Like any edit, they reach Audrey only with Save, and Revert takes them back.
  The page doesn't use RESTORE; it stays in the protocol for other hosts.
- Audrey applies saved settings at once and keeps playing throughout. If it couldn't write its
  flash (`stored: false`), the page says the settings may be gone after a power cycle.
- **Disconnect** (Audrey leaves transfer mode, USB MIDI comes back) with unsaved changes asks
  first; closing the page disconnects too.

## Tests

`tests/run.sh` runs `tests/audrey-transfer.test.mjs`: the scale helpers and templates, the blob,
and the package against the firmware's service built for the host (`tests/harness.cpp`): factory
scales equal the first three templates, an edited scale survives a power cycle, restore, a flash
write failure. The page itself was checked in headless Chrome against an in-page fake Audrey (no
test in the repository yet).
