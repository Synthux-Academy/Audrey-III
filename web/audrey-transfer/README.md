# audrey-transfer

Host side of Audrey's USB settings protocol ([specs/settings.md](../../specs/settings.md)), used by
the Audrey Manager page (`web/index.html`). A single framework-free ES module on top of
[`@synthuxacademy/usb-transfer`](https://github.com/Synthux-Academy/usb-transfer), which brings the
frames, the SysEx switch to transfer mode and connecting. Not published to npm (`private`); the
page imports it by path and maps `@synthuxacademy/usb-transfer` to `web/usb-transfer` (a symlink
to the submodule's `js/`) with an import map.

```js
import { connect, TEMPLATES, scaleNotes } from "./audrey-transfer/index.js";

const { link } = await connect();               // from a click; see the page for authorisation
const settings = await link.getSettings();      // { modes, currentMode, midiChannel, clockSync }
settings.modes[0].scales[0] = scaleNotes(9, TEMPLATES[0].steps); // A minor pentatonic in mode 1
const { stored } = await link.setSettings(settings);
await link.exit();
```

- `getSettings()`, `getFactory()`, `setSettings(settings)`; the last resolves to
  `{ settings, stored }`, where `stored` is false if Audrey couldn't write its flash.
- Settings: 1–3 `modes` (each its scales, first scale, pressure, body tracking, input ducking;
  `MODE_COLORS` are their LED colours) and the global `midiChannel` and `clockSync`.
  `currentMode` is the mode Audrey plays; it keeps its own on `setSettings`.
- `TEMPLATES`: pentatonic templates, each the four steps above the root. A scale is the root
  (C1–B1), the steps and the octave root: `scaleNotes(root, steps)`, back with `scaleShape(notes)`.
  The firmware's factory scales are the first three templates on C.
- `checkSettings`, `encodeSettings`, `decodeSettings`, `cloneSettings`: the 80-byte settings blob.

Tests: `tests/run.sh` runs `tests/audrey-transfer.test.mjs` against the firmware's service built
for the host.
