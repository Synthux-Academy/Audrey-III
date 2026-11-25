// The settings protocol (specs/settings.md) against build/harness, a host build of
// src/transfer/service.cpp and src/settings.cpp, over a fake Web Serial port, with the
// shared client from lib/usb-transfer. Run through run.sh.
import { test } from "node:test";
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { defineDevice, Link, DeviceError, STATUS } from "../lib/usb-transfer/js/index.js";

const HARNESS = process.env.HARNESS;
assert.ok(HARNESS, "HARNESS must point to the built harness, use run.sh");

const CMD = { get: 0x10, getFactory: 0x11, set: 0x12, restore: 0x13 };
const INVALID_SETTINGS = 5;
const STORAGE_ERROR = 6;
const BLOB_SIZE = 32;

const AUDREY = defineDevice({
  name: "Audrey III",
  magic: "AU",
  protoMajor: 1,
  maxPayload: 64,
  statusText: [, , , , , "Invalid settings.", "Saved, but may not survive a power cycle."],
  parseHello: p => ({
    protoMajor: p[1],
    protoMinor: p[2],
    blobSize: p[4] | (p[5] << 8),
    firmware: new TextDecoder().decode(p.subarray(8, 24)).replace(/\0+$/, ""),
  }),
});

function decode(blob) {
  const count = blob[1];
  const scales = [];
  for (let s = 0; s < count; s++) scales.push([...blob.subarray(8 + s * 6, 14 + s * 6)]);
  return { layout: blob[0], defaultScale: blob[2], midiChannel: blob[3], sensitivity: blob[4], clockSync: !!blob[5], scales };
}

function encode({ defaultScale = 0, midiChannel = 0, sensitivity = 1, clockSync = true, scales }) {
  const blob = new Uint8Array(BLOB_SIZE);
  blob[0] = 1;
  blob[1] = scales.length;
  blob[2] = defaultScale;
  blob[3] = midiChannel;
  blob[4] = sensitivity;
  blob[5] = clockSync ? 1 : 0;
  scales.forEach((notes, s) => blob.set(notes, 8 + s * 6));
  return blob;
}

const blobOf = reply => reply.subarray(4, 4 + BLOB_SIZE);

const FACTORY = {
  layout: 1, defaultScale: 1, midiChannel: 0, sensitivity: 1, clockSync: true,
  scales: [[24, 27, 31, 32, 34, 36], [24, 27, 31, 33, 36, 41], [24, 28, 31, 34, 38, 41]],
};

const USER = { defaultScale: 1, midiChannel: 10, sensitivity: 2, clockSync: false, scales: [[36, 39, 43, 46, 48, 51], [40, 44, 47, 52, 56, 59]] };

/* Starts the harness on a flash file (one run = one power cycle) and says HELLO. */
async function startDevice(flashFile, env = {}) {
  const child = spawn(HARNESS, [], { stdio: ["pipe", "pipe", "pipe"], env: { ...process.env, FLASH_FILE: flashFile, ...env } });
  let stderr = "";
  child.stderr.on("data", d => { stderr += d; });
  const exited = new Promise(resolve => child.on("exit", code => resolve(code)));

  const queue = [];
  let wake = null;
  let ended = false;
  child.stdout.on("data", d => { queue.push(new Uint8Array(d)); wake?.(); });
  child.stdout.on("end", () => { ended = true; wake?.(); });
  const port = {
    async open() {},
    async close() {},
    readable: {
      getReader: () => ({
        async read() {
          while (!queue.length && !ended) await new Promise(resolve => { wake = resolve; });
          return queue.length ? { value: queue.shift(), done: false } : { done: true };
        },
        async cancel() {},
        releaseLock() {},
      }),
    },
    writable: { getWriter: () => ({ write: bytes => child.stdin.write(Buffer.from(bytes)), releaseLock() {} }) },
  };

  const link = await Link.open(port, AUDREY);
  const info = await link.hello();
  return {
    link, info,
    async stop() {
      if (!link.closed) await link.exit();
      const code = await exited;
      assert.equal(code, 0, `harness exited with ${code}: ${stderr}`);
      return Number(/applied (\d+)/.exec(stderr)?.[1]);
    },
  };
}

function withFlash(body) {
  return async () => {
    const dir = mkdtempSync(join(tmpdir(), "audrey-flash-"));
    try { await body(join(dir, "flash.bin")); } finally { rmSync(dir, { recursive: true, force: true }); }
  };
}

test("hello: protocol 1.0, blob size, firmware version", withFlash(async flash => {
  const device = await startDevice(flash);
  assert.equal(device.info.protoMajor, 1);
  assert.equal(device.info.protoMinor, 0);
  assert.equal(device.info.blobSize, BLOB_SIZE);
  assert.match(device.info.firmware, /^\d+\.\d+\.\d+/);
  await device.stop();
}));

test("a blank device has the factory settings", withFlash(async flash => {
  const device = await startDevice(flash);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), FACTORY);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.getFactory))), FACTORY);
  assert.equal(await device.stop(), 0);
}));

test("set: applied, stored, and still there after a power cycle", withFlash(async flash => {
  let device = await startDevice(flash);
  const reply = await device.link.request(CMD.set, encode(USER));
  assert.deepEqual(decode(blobOf(reply)), { layout: 1, ...USER });
  assert.equal(await device.stop(), 1);

  device = await startDevice(flash);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), { layout: 1, ...USER });
  // the factory values don't change
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.getFactory))), FACTORY);
  await device.stop();
}));

test("invalid settings are rejected and change nothing", withFlash(async flash => {
  const device = await startDevice(flash);
  const rejected = e => e instanceof DeviceError && e.status === INVALID_SETTINGS && /Invalid settings/.test(e.message);
  const bad = [
    encode({ ...USER, defaultScale: 2 }),                     // past the scale count
    encode({ ...USER, midiChannel: 17 }),
    encode({ ...USER, sensitivity: 3 }),
    encode({ ...USER, scales: [[15, 39, 43, 46, 48, 51]] }),  // below the engine's range
    encode({ ...USER, scales: [[36, 39, 43, 46, 48, 73]] }),  // above it
    encode({ ...USER, scales: [] }),
    encode({ ...USER, scales: [...USER.scales, ...USER.scales] }).subarray(0, BLOB_SIZE), // 4 scales
    (() => { const b = encode(USER); b[0] = 2; return b; })(), // another layout
    (() => { const b = encode(USER); b[31] = 1; return b; })(), // reserved
    encode(USER).subarray(0, 31),                               // short
  ];
  for (const blob of bad) await assert.rejects(device.link.request(CMD.set, blob), rejected);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), FACTORY);
  assert.equal(await device.stop(), 0);
}));

test("restore: per group and all, stored", withFlash(async flash => {
  let device = await startDevice(flash);
  const { link } = device;
  await link.request(CMD.set, encode(USER));

  let now = decode(blobOf(await link.request(CMD.restore, new Uint8Array([0x02])))); // MIDI channel
  assert.equal(now.midiChannel, FACTORY.midiChannel);
  assert.deepEqual(now.scales, USER.scales);

  now = decode(blobOf(await link.request(CMD.restore, new Uint8Array([0x01])))); // scales
  assert.deepEqual(now.scales, FACTORY.scales);
  assert.equal(now.defaultScale, FACTORY.defaultScale);
  assert.equal(now.sensitivity, USER.sensitivity);
  assert.equal(now.clockSync, USER.clockSync);

  now = decode(blobOf(await link.request(CMD.restore, new Uint8Array([0x04])))); // pressure
  assert.equal(now.sensitivity, FACTORY.sensitivity);
  now = decode(blobOf(await link.request(CMD.restore, new Uint8Array([0x08])))); // clock sync
  assert.deepEqual(now, FACTORY);

  await link.request(CMD.set, encode(USER));
  assert.deepEqual(decode(blobOf(await link.request(CMD.restore, new Uint8Array([0x0F])))), FACTORY);

  const status = s => e => e instanceof DeviceError && e.status === s;
  await assert.rejects(link.request(CMD.restore, new Uint8Array([0x00])), status(INVALID_SETTINGS));
  await assert.rejects(link.request(CMD.restore, new Uint8Array([0x10])), status(INVALID_SETTINGS));
  await assert.rejects(link.request(CMD.restore, new Uint8Array(0)), status(STATUS.badArg));
  assert.equal(await device.stop(), 7);

  device = await startDevice(flash);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), FACTORY);
  await device.stop();
}));

test("a flash that fails to write: in use, reported, gone after a power cycle", withFlash(async flash => {
  let device = await startDevice(flash, { FAULT: "program" });
  await assert.rejects(device.link.request(CMD.set, encode(USER)), e => {
    assert.ok(e instanceof DeviceError && e.status === STORAGE_ERROR, String(e));
    assert.deepEqual(decode(blobOf(e.reply)), { layout: 1, ...USER });
    return true;
  });
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), { layout: 1, ...USER });
  assert.equal(await device.stop(), 1);

  device = await startDevice(flash);
  assert.deepEqual(decode(blobOf(await device.link.request(CMD.get))), FACTORY);
  await device.stop();
}));

test("many saves across a sector switch", withFlash(async flash => {
  // 2048 records fill a sector; a run of saves crosses into the other one
  let device = await startDevice(flash);
  for (let i = 0; i < 2100; i++) {
    await device.link.request(CMD.set, encode({ ...USER, midiChannel: 1 + (i % 16) }));
  }
  await device.stop();
  device = await startDevice(flash);
  assert.equal(decode(blobOf(await device.link.request(CMD.get))).midiChannel, 1 + (2099 % 16));
  await device.stop();
}));
