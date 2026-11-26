/**
 * Audrey USB settings protocol, host side.
 *
 * Switches Audrey into transfer mode over USB MIDI (SysEx), reads and writes its
 * settings over Web Serial, and builds scales from pentatonic templates. Framework-free
 * ES module; the firmware side is src/settings.* and src/transfer/ of the same
 * repository, the protocol is in specs/settings.md.
 *
 * The frames, the SysEx switch, loss recovery and connecting are the shared part,
 * @synthuxacademy/usb-transfer (lib/usb-transfer); this module adds Audrey's commands
 * and settings.
 *
 * MIT License, Copyright (c) 2026 Synthux Academy
 */

import {
  defineDevice,
  Link,
  DeviceError,
  TimeoutError,
  NeedsAuthorizationError,
  MidiPortNotFoundError,
  ProtocolMismatchError,
  isSupported,
  connect as baseConnect,
  authorizePort as baseAuthorizePort,
} from "@synthuxacademy/usb-transfer";

export {
  DeviceError, TimeoutError, NeedsAuthorizationError, MidiPortNotFoundError, ProtocolMismatchError,
  isSupported,
};

// Protocol ///////////////////////////////////////////////////////////////////

/** Protocol version this module speaks. */
export const PROTO_MAJOR = 1;
export const PROTO_MINOR = 1; // 1.1: bodyTracking and inputDucking

export const CMD = Object.freeze({
  get: 0x10,
  getFactory: 0x11,
  set: 0x12,
  restore: 0x13,
});

export const STATUS = Object.freeze({
  invalidSettings: 5,
  storageError: 6,
});

const STATUS_TEXT = [, , , , ,
  "Audrey rejected the settings. Update its firmware or reload this page.",
  "Audrey uses the new settings, but couldn't store them: they may be gone after a power cycle.",
];

/** RESTORE groups */
export const GROUP = Object.freeze({
  scales: 1 << 0, // scales and the power-up scale
  midiChannel: 1 << 1,
  pressure: 1 << 2,
  clockSync: 1 << 3,
  bodyTracking: 1 << 4, // protocol 1.1
  inputDucking: 1 << 5, // protocol 1.1
  all: 0x3F,
});

// Settings ///////////////////////////////////////////////////////////////////

export const BLOB_SIZE = 32;
const LAYOUT_VERSION = 1;
const SCALES_AT = 8;

export const MAX_SCALES = 3;
/** One note per note plate, plate 6 (left) first */
export const SCALE_NOTES = 6;
/** The engine's range */
export const MIN_NOTE = 16;
export const MAX_NOTE = 72;
/** 0 low, 1 mid, 2 high */
export const SENSITIVITIES = Object.freeze(["Low", "Mid", "High"]);
/** The LED colour under plate 3 (Tap held) for each scale slot */
export const SLOT_COLORS = Object.freeze(["#ffc000", "#00ffff", "#ff5000"]);

/**
 * Settings as the page edits them:
 *   scales: 1–3 arrays of 6 MIDI notes, plate 6 first
 *   defaultScale: index of the power-up scale
 *   midiChannel: 0 = all, 1–16
 *   sensitivity: power-up pressure sensitivity, 0–2
 *   clockSync: follow a MIDI clock
 *   bodyTracking: power-up body tracking (Tap + body knob)
 *   inputDucking: power-up input ducking (Tap + input knob)
 * Protocol 1.0 firmware has no bodyTracking / inputDucking: they read false, and must stay
 * false when written to it (its blob has 0 there).
 */
export function decodeSettings(blob) {
  if (blob.length < BLOB_SIZE) throw new Error(`Settings are ${blob.length} bytes, expected ${BLOB_SIZE}.`);
  if (blob[0] !== LAYOUT_VERSION) throw new Error(`Unknown settings layout ${blob[0]}. Update this page.`);
  const count = blob[1];
  const scales = [];
  for (let s = 0; s < count && s < MAX_SCALES; s++) {
    scales.push([...blob.subarray(SCALES_AT + s * SCALE_NOTES, SCALES_AT + (s + 1) * SCALE_NOTES)]);
  }
  return {
    scales, defaultScale: blob[2], midiChannel: blob[3], sensitivity: blob[4], clockSync: blob[5] === 1,
    bodyTracking: blob[6] === 1, inputDucking: blob[7] === 1,
  };
}

export function encodeSettings(settings) {
  const problem = checkSettings(settings);
  if (problem) throw new Error(problem);
  const blob = new Uint8Array(BLOB_SIZE);
  blob[0] = LAYOUT_VERSION;
  blob[1] = settings.scales.length;
  blob[2] = settings.defaultScale;
  blob[3] = settings.midiChannel;
  blob[4] = settings.sensitivity;
  blob[5] = settings.clockSync ? 1 : 0;
  blob[6] = settings.bodyTracking ? 1 : 0;
  blob[7] = settings.inputDucking ? 1 : 0;
  settings.scales.forEach((notes, s) => blob.set(notes, SCALES_AT + s * SCALE_NOTES));
  return blob;
}

/** What's wrong with the settings, as the firmware checks them, or "" */
export function checkSettings(settings) {
  const { scales, defaultScale, midiChannel, sensitivity } = settings;
  if (!Array.isArray(scales) || scales.length < 1 || scales.length > MAX_SCALES) return `Audrey takes 1 to ${MAX_SCALES} scales.`;
  if (!Number.isInteger(defaultScale) || defaultScale < 0 || defaultScale >= scales.length) return "The power-up scale isn't one of the scales.";
  if (!Number.isInteger(midiChannel) || midiChannel < 0 || midiChannel > 16) return "The MIDI channel is 1 to 16, or all.";
  if (!Number.isInteger(sensitivity) || sensitivity < 0 || sensitivity >= SENSITIVITIES.length) return "Unknown pressure sensitivity.";
  for (const notes of scales) {
    if (notes.length !== SCALE_NOTES) return `A scale has ${SCALE_NOTES} notes.`;
    if (notes.some(n => !Number.isInteger(n) || n < MIN_NOTE || n > MAX_NOTE)) {
      return `Scale notes are ${noteName(MIN_NOTE)} to ${noteName(MAX_NOTE)}.`;
    }
  }
  return "";
}

/** Same bytes on the device; false if either is invalid */
export function sameSettings(a, b) {
  try {
    const x = encodeSettings(a);
    const y = encodeSettings(b);
    return x.every((byte, i) => byte === y[i]);
  } catch {
    return false;
  }
}

// Scales /////////////////////////////////////////////////////////////////////

export const NOTE_NAMES = Object.freeze(["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"]);
/** Interval names of the steps above the root, by semitones */
export const INTERVAL_NAMES = Object.freeze(["Root", "m2", "M2", "m3", "M3", "P4", "TT", "P5", "m6", "M6", "m7", "M7", "Octave"]);

/** The root C1–B1: the editor writes scales from here */
export const ROOT_BASE = 24;

export function noteName(midi) {
  return NOTE_NAMES[midi % 12] + (Math.floor(midi / 12) - 1);
}

/**
 * Pentatonic templates: the four steps above the root, in semitones. A scale is the
 * root, these four and the octave root. The firmware's factory scales are the first
 * three on C (src/settings.h kFactoryScales).
 */
export const TEMPLATES = Object.freeze([
  { name: "Minor pentatonic", steps: [3, 5, 7, 10] },
  { name: "Kumoi", steps: [2, 3, 7, 9] },
  { name: "Dominant pentatonic", steps: [2, 4, 7, 10] },
  { name: "Major pentatonic", steps: [2, 4, 7, 9] },
  { name: "Suspended (Egyptian)", steps: [2, 5, 7, 10] },
  { name: "Blues minor (Man gong)", steps: [3, 5, 8, 10] },
  { name: "Blues major (Ritusen)", steps: [2, 5, 7, 9] },
  { name: "Hirajoshi", steps: [2, 3, 7, 8] },
  { name: "In (Miyako-bushi)", steps: [1, 5, 7, 8] },
  { name: "Iwato", steps: [1, 5, 6, 10] },
  { name: "Pelog", steps: [1, 3, 7, 8] },
].map(t => Object.freeze({ ...t, steps: Object.freeze(t.steps) })));

/** The 6 notes of root (0 = C … 11 = B) + steps + octave root */
export function scaleNotes(root, steps) {
  const base = ROOT_BASE + root;
  return [base, ...steps.map(s => base + s), base + 12];
}

/**
 * { root, steps } if the notes have the editor's shape (root C1–B1, four rising steps
 * inside the octave, the octave root), else null.
 */
export function scaleShape(notes) {
  if (notes.length !== SCALE_NOTES) return null;
  const base = notes[0];
  if (base < ROOT_BASE || base >= ROOT_BASE + 12 || notes[SCALE_NOTES - 1] !== base + 12) return null;
  const steps = notes.slice(1, SCALE_NOTES - 1).map(n => n - base);
  for (let i = 0; i < steps.length; i++) {
    if (steps[i] < 1 || steps[i] > 11 || (i > 0 && steps[i] <= steps[i - 1])) return null;
  }
  return { root: base - ROOT_BASE, steps };
}

/** The template these steps match, or null */
export function findTemplate(steps) {
  return TEMPLATES.find(t => t.steps.every((s, i) => s === steps[i])) || null;
}

// Link ///////////////////////////////////////////////////////////////////////

/** One open serial connection to an Audrey in transfer mode. */
export class AudreyLink extends Link {
  constructor(port, device = DEVICE) {
    super(port, device);
  }

  static open(port) {
    return super.open(port, DEVICE);
  }

  /** The settings in use */
  async getSettings() {
    return decodeSettings((await this.request(CMD.get)).subarray(4));
  }

  /** The firmware's factory settings */
  async getFactory() {
    return decodeSettings((await this.request(CMD.getFactory)).subarray(4));
  }

  /**
   * Applies and stores the settings. Resolves to { settings, stored }: the settings in
   * use, and false for stored if they couldn't be written to flash.
   */
  setSettings(settings) {
    return this._store(CMD.set, encodeSettings(settings));
  }

  /** Sets the GROUP bits to factory and stores; resolves like setSettings. */
  restore(groups) {
    return this._store(CMD.restore, new Uint8Array([groups]));
  }

  async _store(type, payload) {
    try {
      return { settings: decodeSettings((await this.request(type, payload)).subarray(4)), stored: true };
    } catch (e) {
      if (e instanceof DeviceError && e.status === STATUS.storageError) {
        return { settings: decodeSettings(e.reply.subarray(4)), stored: false };
      }
      throw e;
    }
  }
}

function parseHello(p) {
  return {
    protoMajor: p[1],
    protoMinor: p[2],
    blobSize: p[4] | (p[5] << 8),
    firmware: new TextDecoder().decode(p.subarray(8, 24)).replace(/\0+$/, ""),
  };
}

/** Audrey as @synthuxacademy/usb-transfer sees it. */
export const DEVICE = defineDevice({
  name: "Audrey III",
  magic: "AU",
  protoMajor: PROTO_MAJOR,
  midiPortName: /audrey/i,
  connectHint: "Is it connected over USB, with a release (not DEBUG) firmware?",
  maxPayload: 64,
  statusText: STATUS_TEXT,
  parseHello,
  storageKey: "audrey",
  logTag: "audrey",
  Link: AudreyLink,
});

/**
 * Connects to an Audrey: reuses a port already in transfer mode, otherwise switches it
 * over USB MIDI and waits for its serial port. On first use, once the click has
 * expired, throws NeedsAuthorizationError: call authorizePort() from a fresh click.
 */
export function connect(options = {}) {
  return baseConnect(DEVICE, options);
}

/** Shows the browser's port picker, so it must run from a click. */
export function authorizePort(options = {}) {
  return baseAuthorizePort(DEVICE, options);
}
