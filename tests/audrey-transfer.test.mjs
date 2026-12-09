// web/audrey-transfer (the page's package) against build/harness, the firmware's
// settings service on the host. Run through run.sh.
import { test } from "node:test";
import assert from "node:assert/strict";
import { startHarness, withFlash } from "./harness.mjs";
import {
  AudreyLink, TEMPLATES, ROOT_BASE, BLOB_SIZE, STATUS, MODE_COLORS, MAX_MODES, DEFAULT_BEND_RANGE,
  scaleNotes, scaleShape, findTemplate, noteName, checkSettings, encodeSettings, decodeSettings, sameSettings,
  cloneSettings, cloneMode, DeviceError,
} from "../web/audrey-transfer/index.js";

async function open(flashFile, env) {
  const harness = startHarness(flashFile, env);
  const link = await AudreyLink.open(harness.port);
  const info = await link.hello();
  return {
    link, info,
    async stop() {
      await link.exit();
      return harness.exited();
    },
  };
}

test("scales: notes from root and steps, and back", () => {
  assert.deepEqual(scaleNotes(0, [3, 5, 7, 10]), [24, 27, 29, 31, 34, 36]);
  assert.deepEqual(scaleNotes(11, [2, 4, 7, 9]), [35, 37, 39, 42, 44, 47]); // B major pentatonic
  for (let root = 0; root < 12; root++) {
    for (const t of TEMPLATES) assert.deepEqual(scaleShape(scaleNotes(root, t.steps)), { root, steps: [...t.steps] });
  }
  assert.equal(scaleShape([24, 27, 31, 33, 36, 41]), null);   // ends above the octave
  assert.equal(scaleShape([24, 27, 27, 31, 34, 36]), null);   // a step twice
  assert.equal(scaleShape([24, 29, 27, 31, 34, 36]), null);   // not rising
  assert.equal(scaleShape([36, 39, 41, 43, 46, 48]), null);   // root above B1
  assert.equal(findTemplate([2, 3, 7, 9]).name, "Kumoi");
  assert.equal(findTemplate([1, 2, 3, 4]), null);
  assert.equal(noteName(ROOT_BASE), "C1");
  assert.equal(noteName(47), "B2");
});

test("templates: unique, pentatonic, inside the octave", () => {
  const keys = new Set(TEMPLATES.map(t => t.steps.join()));
  assert.equal(keys.size, TEMPLATES.length);
  for (const t of TEMPLATES) {
    assert.equal(t.steps.length, 4, t.name);
    t.steps.forEach((s, i) => assert.ok(s >= 1 && s <= 11 && (i === 0 || s > t.steps[i - 1]), t.name));
  }
});

test("settings blob: round trip and the firmware's checks", () => {
  const mode = { scales: [scaleNotes(9, TEMPLATES[3].steps)], defaultScale: 0, sensitivity: 2, bodyTracking: true, inputDucking: false, pumpSize: 1 };
  const settings = {
    modes: [mode, { ...cloneMode(mode), scales: [scaleNotes(2, TEMPLATES[0].steps), scaleNotes(4, TEMPLATES[1].steps)], defaultScale: 1 }],
    currentMode: 1, midiChannel: 16, clockSync: false, bendRange: 12,
  };
  const blob = encodeSettings(settings);
  assert.equal(blob.length, BLOB_SIZE);
  assert.deepEqual(decodeSettings(blob), settings);
  assert.ok(sameSettings(settings, decodeSettings(blob)));
  const copy = cloneSettings(settings);
  copy.modes[1].scales[0][0] = 30;
  assert.equal(settings.modes[1].scales[0][0], 26); // a deep copy
  const withMode = change => { const s2 = cloneSettings(settings); change(s2.modes[0]); return s2; };
  assert.match(checkSettings({ ...settings, currentMode: 2 }), /current mode/);
  assert.match(checkSettings({ ...settings, modes: [] }), /1 to 3 modes/);
  assert.match(checkSettings({ ...settings, midiChannel: 17 }), /MIDI channel/);
  assert.match(checkSettings({ ...settings, bendRange: 13 }), /pitch bend range/);
  assert.equal(checkSettings({ ...settings, bendRange: 0 }), "");
  // Layout 2 (2.1 firmware) has no bend range: it reads with the default
  const old = encodeSettings(settings);
  old[0] = 2;
  old[5] = 0;
  assert.deepEqual(decodeSettings(old), { ...settings, bendRange: DEFAULT_BEND_RANGE });
  assert.match(checkSettings(withMode(m => { m.defaultScale = 1; })), /first scale/);
  assert.match(checkSettings(withMode(m => { m.scales = []; })), /1 to 3 scales/);
  assert.match(checkSettings(withMode(m => { m.scales = [[15, 20, 22, 24, 26, 27]]; })), /E0 to C5/);
  assert.throws(() => encodeSettings(withMode(m => { m.sensitivity = 3; })), /sensitivity/);
  assert.throws(() => encodeSettings(withMode(m => { m.pumpSize = 3; })), /pump size/);
  assert.equal(MODE_COLORS.length, MAX_MODES);
});

test("factory: one mode, its scales the first three templates on C", withFlash(async flash => {
  const device = await open(flash);
  const factory = await device.link.getFactory();
  assert.equal(factory.modes.length, 1);
  assert.deepEqual(factory.modes[0].scales, TEMPLATES.slice(0, 3).map(t => scaleNotes(0, t.steps)));
  assert.equal(factory.modes[0].defaultScale, 0);
  assert.equal(factory.bendRange, DEFAULT_BEND_RANGE);
  assert.deepEqual(await device.link.getSettings(), factory);
  await device.stop();
}));

test("edited modes are stored and read back after a power cycle", withFlash(async flash => {
  let device = await open(flash);
  const settings = await device.link.getSettings();
  const second = cloneMode(settings.modes[0]);
  second.scales = [scaleNotes(11, TEMPLATES[7].steps), scaleNotes(4, [1, 4, 6, 11])]; // B hirajoshi, a custom one
  second.defaultScale = 1;
  second.sensitivity = 0;
  second.bodyTracking = true;
  second.inputDucking = true;
  second.pumpSize = 2;
  settings.modes.push(second, cloneMode(second));
  settings.midiChannel = 3;
  settings.clockSync = false;
  settings.bendRange = 7;
  const result = await device.link.setSettings(settings);
  assert.ok(result.stored);
  assert.deepEqual(result.settings, settings);
  assert.equal(await device.stop(), 1);

  device = await open(flash);
  assert.deepEqual(await device.link.getSettings(), settings);
  await device.stop();
}));

test("setSettings keeps the mode Audrey plays", withFlash(async flash => {
  let device = await open(flash);
  const settings = await device.link.getSettings();
  settings.modes.push(cloneMode(settings.modes[0]), cloneMode(settings.modes[0]));
  await device.link.setSettings(settings);
  await device.stop();
  device = await open(flash, { SWITCH_MODE: "2" });
  const { settings: now } = await device.link.setSettings({ ...settings, currentMode: 0 });
  assert.equal(now.currentMode, 2);
  await device.stop();
}));

test("a flash write failure: the settings are in use, stored is false", withFlash(async flash => {
  const device = await open(flash, { FAULT: "program" });
  const settings = await device.link.getSettings();
  settings.midiChannel = 9;
  const result = await device.link.setSettings(settings);
  assert.equal(result.stored, false);
  assert.equal(result.settings.midiChannel, 9);
  await assert.rejects(device.link.setSettings({ ...settings, modes: [] }), /1 to 3 modes/);
  await device.stop();
}));
