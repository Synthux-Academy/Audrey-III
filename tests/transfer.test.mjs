// The settings protocol (specs/settings.md) against build/harness, a host build of
// src/transfer/service.cpp and src/settings.cpp, over a fake Web Serial port, with the
// shared client from lib/usb-transfer, at the byte level. Run through run.sh.
import { test } from "node:test";
import assert from "node:assert/strict";
import { startHarness, withFlash } from "./harness.mjs";
import { defineDevice, Link, DeviceError, STATUS } from "../lib/usb-transfer/js/index.js";

const CMD = { get: 0x10, getFactory: 0x11, set: 0x12 };
const INVALID_SETTINGS = 5;
const STORAGE_ERROR = 6;
const BLOB_SIZE = 80;

const AUDREY = defineDevice({
  name: "Audrey III",
  magic: "AU",
  protoMajor: 2,
  maxPayload: 128,
  statusText: [, , , , , "Invalid settings.", "Saved, but may not survive a power cycle."],
  parseHello: p => ({
    protoMajor: p[1],
    protoMinor: p[2],
    blobSize: p[4] | (p[5] << 8),
    firmware: new TextDecoder().decode(p.subarray(8, 24)).replace(/\0+$/, ""),
  }),
});

// The 80-byte blob: header (8), 3 modes of 24
function decode(blob) {
  const modes = [];
  for (let m = 0; m < blob[1]; m++) {
    const b = blob.subarray(8 + m * 24, 32 + m * 24);
    const scales = [];
    for (let s = 0; s < b[0]; s++) scales.push([...b.subarray(6 + s * 6, 12 + s * 6)]);
    modes.push({ scales, defaultScale: b[1], sensitivity: b[2], bodyTracking: !!b[3], inputDucking: !!b[4], pumpSize: b[5] });
  }
  return { layout: blob[0], currentMode: blob[2], midiChannel: blob[3], clockSync: !!blob[4], bendRange: blob[5], modes };
}

function encode({ currentMode = 0, midiChannel = 0, clockSync = true, bendRange = 2, modes }, layout = 3) {
  const blob = new Uint8Array(BLOB_SIZE);
  blob.set([layout, modes.length, currentMode, midiChannel, clockSync ? 1 : 0, layout === 3 ? bendRange : 0]);
  modes.forEach((m, i) => {
    const at = 8 + i * 24;
    blob.set([m.scales.length, m.defaultScale, m.sensitivity, m.bodyTracking ? 1 : 0, m.inputDucking ? 1 : 0, m.pumpSize], at);
    m.scales.forEach((notes, s) => blob.set(notes, at + 6 + s * 6));
  });
  return blob;
}

const blobOf = reply => reply.subarray(4, 4 + BLOB_SIZE);

const FACTORY_MODE = {
  scales: [[24, 27, 29, 31, 34, 36], [24, 26, 27, 31, 33, 36], [24, 26, 28, 31, 34, 36]],
  defaultScale: 0, sensitivity: 1, bodyTracking: true, inputDucking: false, pumpSize: 0,
};
const FACTORY = { layout: 3, currentMode: 0, midiChannel: 0, clockSync: true, bendRange: 2, modes: [FACTORY_MODE] };

const USER = {
  midiChannel: 10, clockSync: false, bendRange: 7,
  modes: [
    { scales: [[36, 39, 43, 46, 48, 51], [40, 44, 47, 52, 56, 59]], defaultScale: 1, sensitivity: 2, bodyTracking: true, inputDucking: false, pumpSize: 1 },
    { scales: [[30, 33, 35, 37, 40, 42]], defaultScale: 0, sensitivity: 0, bodyTracking: false, inputDucking: true, pumpSize: 2 },
    { scales: [[25, 27, 30, 32, 34, 37]], defaultScale: 0, sensitivity: 1, bodyTracking: true, inputDucking: true, pumpSize: 0 },
  ],
};

/* Starts the harness on a flash file (one run = one power cycle) and says HELLO. */
async function startDevice(flashFile, env = {}) {
  const harness = startHarness(flashFile, env);
  const link = await Link.open(harness.port, AUDREY);
  const info = await link.hello();
  return {
    link, info,
    async stop() {
      if (!link.closed) await link.exit();
      return harness.exited();
    },
  };
}

test("hello: protocol 2.2, blob size, firmware version", withFlash(async flash => {
  const device = await startDevice(flash);
  assert.equal(device.info.protoMajor, 2);
  assert.equal(device.info.protoMinor, 2);
  assert.equal(device.info.blobSize, BLOB_SIZE);
  assert.match(device.info.firmware, /^\d+\.\d+\.\d+/);
  await device.stop();
}));

test("a blank device has the factory settings: one mode", withFlash(async flash => {
  const device = await startDevice(flash);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), FACTORY);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.getFactory))), FACTORY);
  assert.equal(await device.stop(), 0);
}));

test("set: three modes applied, stored, and still there after a power cycle", withFlash(async flash => {
  let device = await startDevice(flash);
  const reply = await device.link.request(CMD.set, encode(USER));
  assert.deepEqual(decode(blobOf(reply)), { layout: 3, currentMode: 0, ...USER });
  assert.equal(await device.stop(), 1);

  device = await startDevice(flash);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), { layout: 3, currentMode: 0, ...USER });
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.getFactory))), FACTORY);
  await device.stop();
}));

test("set keeps the mode Audrey plays, unless that mode is gone", withFlash(async flash => {
  let device = await startDevice(flash);
  await device.link.request(CMD.set, encode(USER));
  await device.stop();
  // Next power-up, Audrey switches to mode 3 (Tap + plate 6)
  device = await startDevice(flash, { SWITCH_MODE: "2" });
  assert.equal(decode(blobOf(await device.link.request(CMD.get))).currentMode, 2);
  // A page that read mode 1 earlier saves: Audrey keeps playing mode 3
  let now = decode(blobOf(await device.link.request(CMD.set, encode({ ...USER, currentMode: 0, midiChannel: 5 }))));
  assert.equal(now.currentMode, 2);
  assert.equal(now.midiChannel, 5);
  // The page removes modes 2 and 3: the last mode left plays
  now = decode(blobOf(await device.link.request(CMD.set, encode({ ...USER, modes: USER.modes.slice(0, 1) }))));
  assert.equal(now.currentMode, 0);
  assert.equal(now.modes.length, 1);
  await device.stop();
  // and that's what's stored
  device = await startDevice(flash);
  assert.equal(decode(blobOf(await device.link.request(CMD.get))).modes.length, 1);
  await device.stop();
}));

test("a mode switch is stored: Audrey starts in it", withFlash(async flash => {
  let device = await startDevice(flash);
  await device.link.request(CMD.set, encode(USER));
  await device.stop();
  device = await startDevice(flash, { SWITCH_MODE: "1" });
  await new Promise(resolve => setTimeout(resolve, 3300)); // stored 3 s after the switch
  await device.stop();
  device = await startDevice(flash);
  assert.equal(decode(blobOf(await device.link.request(CMD.get))).currentMode, 1);
  await device.stop();
}));

test("set: a layout 2 blob (an older page) takes, with the default bend range", withFlash(async flash => {
  const device = await startDevice(flash);
  const reply = await device.link.request(CMD.set, encode(USER, 2));
  assert.deepEqual(decode(blobOf(reply)), { layout: 3, currentMode: 0, ...USER, bendRange: 2 });
  await device.stop();
}));

test("invalid settings are rejected and change nothing", withFlash(async flash => {
  const device = await startDevice(flash);
  const rejected = e => e instanceof DeviceError && e.status === INVALID_SETTINGS && /Invalid settings/.test(e.message);
  const tweak = (at, value) => { const b = encode(USER); b[at] = value; return b; };
  const bad = [
    tweak(0, 1),                 // another layout
    tweak(1, 0),                 // no mode
    tweak(1, 4),                 // too many
    tweak(2, 3),                 // current mode past the count
    tweak(3, 17),                // MIDI channel
    tweak(4, 2),                 // clock sync
    tweak(5, 13),                // bend range past 12
    tweak(6, 1),                 // reserved
    encode(USER, 2).map((b, i) => (i === 5 ? 1 : b)), // layout 2 with its reserved byte set
    tweak(8 + 1, 2),             // mode 1: default scale past its 2 scales
    tweak(8 + 2, 3),             // sensitivity
    tweak(32 + 3, 2),            // mode 2: body tracking
    tweak(32 + 6, 15),           // a note below the engine's range
    tweak(56 + 11, 73),          // mode 3: a note above it
    tweak(56 + 5, 3),            // mode 3: pump size
    encode({ ...USER, modes: USER.modes.slice(0, 2) }).map((b, i) => (i === 60 ? 1 : b)), // a byte in an unused mode
    encode(USER).subarray(0, BLOB_SIZE - 1),                                               // short
  ];
  for (const blob of bad) await assert.rejects(device.link.request(CMD.set, blob), rejected);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), FACTORY);
  // RESTORE (0x13) is gone in protocol 2
  await assert.rejects(device.link.request(0x13, new Uint8Array([1])), e => e.status === STATUS.unknownCmd);
  assert.equal(await device.stop(), 0);
}));

test("a flash that fails to write: in use, reported, gone after a power cycle", withFlash(async flash => {
  let device = await startDevice(flash, { FAULT: "program" });
  await assert.rejects(device.link.request(CMD.set, encode(USER)), e => {
    assert.ok(e instanceof DeviceError && e.status === STORAGE_ERROR, String(e));
    assert.deepEqual(decode(blobOf(e.reply)), { layout: 3, currentMode: 0, ...USER });
    return true;
  });
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), { layout: 3, currentMode: 0, ...USER });
  assert.equal(await device.stop(), 1);

  device = await startDevice(flash);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), FACTORY);
  await device.stop();
}));

test("many saves across a sector switch", withFlash(async flash => {
  // 1365 records fill a sector; a run of saves crosses into the other one
  let device = await startDevice(flash);
  for (let i = 0; i < 1400; i++) {
    await device.link.request(CMD.set, encode({ ...USER, midiChannel: 1 + (i % 16) }));
  }
  await device.stop();
  device = await startDevice(flash);
  assert.equal(decode(blobOf(await device.link.request(CMD.get))).midiChannel, 1 + (1399 % 16));
  await device.stop();
}));
