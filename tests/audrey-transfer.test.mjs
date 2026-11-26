// web/audrey-transfer (the page's package) against build/harness, the firmware's
// settings service on the host. Run through run.sh.
import { test } from "node:test";
import assert from "node:assert/strict";
import { startHarness, withFlash } from "./harness.mjs";
import {
  AudreyLink, GROUP, TEMPLATES, ROOT_BASE, BLOB_SIZE, STATUS,
  scaleNotes, scaleShape, findTemplate, noteName, checkSettings, encodeSettings, decodeSettings, sameSettings,
  DeviceError,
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
  const settings = { scales: [scaleNotes(9, TEMPLATES[3].steps)], defaultScale: 0, midiChannel: 16, sensitivity: 2, clockSync: false, bodyTracking: true, inputDucking: false };
  const blob = encodeSettings(settings);
  assert.equal(blob.length, BLOB_SIZE);
  assert.deepEqual(decodeSettings(blob), settings);
  assert.ok(sameSettings(settings, decodeSettings(blob)));
  assert.match(checkSettings({ ...settings, defaultScale: 1 }), /power-up/);
  assert.match(checkSettings({ ...settings, midiChannel: 17 }), /MIDI channel/);
  assert.match(checkSettings({ ...settings, scales: [] }), /1 to 3/);
  assert.match(checkSettings({ ...settings, scales: [[15, 20, 22, 24, 26, 27]] }), /E0 to C5/);
  assert.throws(() => encodeSettings({ ...settings, sensitivity: 3 }), /sensitivity/);
});

test("the factory scales are the first three templates on C", withFlash(async flash => {
  const device = await open(flash);
  const factory = await device.link.getFactory();
  assert.deepEqual(factory.scales, TEMPLATES.slice(0, 3).map(t => scaleNotes(0, t.steps)));
  assert.equal(factory.defaultScale, 0);
  assert.deepEqual(await device.link.getSettings(), factory);
  await device.stop();
}));

test("an edited scale is stored and read back after a power cycle", withFlash(async flash => {
  let device = await open(flash);
  const settings = await device.link.getSettings();
  settings.scales = [scaleNotes(11, TEMPLATES[7].steps), scaleNotes(4, [1, 4, 6, 11])]; // B hirajoshi, a custom one
  settings.defaultScale = 1;
  settings.midiChannel = 3;
  settings.sensitivity = 0;
  settings.clockSync = false;
  settings.bodyTracking = true;
  settings.inputDucking = true;
  const result = await device.link.setSettings(settings);
  assert.ok(result.stored);
  assert.deepEqual(result.settings, settings);
  assert.equal(await device.stop(), 1);

  device = await open(flash);
  assert.deepEqual(await device.link.getSettings(), settings);
  await device.stop();
}));

test("restore: one group, then all", withFlash(async flash => {
  const device = await open(flash);
  const factory = await device.link.getFactory();
  const edited = { ...factory, scales: [scaleNotes(2, TEMPLATES[4].steps)], defaultScale: 0, midiChannel: 7, clockSync: false, inputDucking: true };
  await device.link.setSettings(edited);
  let { settings, stored } = await device.link.restore(GROUP.scales);
  assert.ok(stored);
  assert.deepEqual(settings, { ...edited, scales: factory.scales, defaultScale: factory.defaultScale });
  ({ settings } = await device.link.restore(GROUP.all));
  assert.deepEqual(settings, factory);
  await assert.rejects(device.link.restore(0), e => e instanceof DeviceError && e.status === STATUS.invalidSettings && /rejected/.test(e.message));
  await device.stop();
}));

test("a flash write failure: the settings are in use, stored is false", withFlash(async flash => {
  const device = await open(flash, { FAULT: "program" });
  const settings = await device.link.getSettings();
  settings.midiChannel = 9;
  const result = await device.link.setSettings(settings);
  assert.equal(result.stored, false);
  assert.equal(result.settings.midiChannel, 9);
  await device.stop();
}));
