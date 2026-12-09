/**
 * Audrey USB settings protocol, host side (protocol 2: modes).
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
export const PROTO_MAJOR = 2; // 2.0: modes
export const PROTO_MINOR = 2; // 2.1: the mode's pump size. 2.2: the pitch bend range (layout 3)

export const CMD = Object.freeze({
  get: 0x10,
  getFactory: 0x11,
  set: 0x12,
});

export const STATUS = Object.freeze({
  invalidSettings: 5,
  storageError: 6,
});

const STATUS_TEXT = [, , , , ,
  "Audrey rejected the settings. Update its firmware or reload this page.",
  "Audrey uses the new settings, but couldn't store them: they may be gone after a power cycle.",
];

// Settings ///////////////////////////////////////////////////////////////////

export const BLOB_SIZE = 80;
const LAYOUT_VERSION = 3;
/** Layout 2 (2.1 firmware) has no bend range: it reads with the default */
const OLD_LAYOUT_VERSION = 2;
const HEADER_SIZE = 8;
const MODE_SIZE = 24;
const MODE_SCALES_AT = 6;

export const MAX_MODES = 3;
/** The LED colour under plate 6 (Tap held) for each mode: the page's tab colours */
export const MODE_COLORS = Object.freeze(["#ffffff", "#ff0000", "#ffc000"]);
export const MAX_SCALES = 3;
/** One note per note plate, plate 6 (left) first */
export const SCALE_NOTES = 6;
/** The engine's range */
export const MIN_NOTE = 16;
export const MAX_NOTE = 72;
/** 0 low, 1 mid, 2 high */
export const SENSITIVITIES = Object.freeze(["Low", "Mid", "High"]);
/** Auto pump every 1 bar (0, the factory one), 1/2 (1), 1/4 (2) */
export const PUMP_SIZES = Object.freeze(["1 bar", "1/2", "1/4"]);
/** Pitch bend range, semitones either way; 0 ignores the wheel */
export const DEFAULT_BEND_RANGE = 2;
export const MAX_BEND_RANGE = 12;
/** The LED colour under plate 3 (Tap held) for each scale slot */
export const SLOT_COLORS = Object.freeze(["#ffffff", "#ff0000", "#ffc000"]);

/**
 * Settings as the page edits them:
 *   modes: 1–3 modes, switched on Audrey with Tap + plate 6, each:
 *     scales: 1–3 arrays of 6 MIDI notes, plate 6 first
 *     defaultScale: index of the scale the mode starts with
 *     sensitivity: pressure sensitivity, 0–2
 *     bodyTracking: body tracking (Tap + plate 1)
 *     inputDucking: input ducking (Tap + input knob)
 *     pumpSize: how often auto pump ducks, an index of PUMP_SIZES
 *   currentMode: the mode Audrey plays (and starts in). Audrey keeps its own on SET.
 *   midiChannel: 0 = all, 1–16, for every mode
 *   clockSync: follow a MIDI clock, for every mode
 *   bendRange: pitch bend range in semitones either way, 0–MAX_BEND_RANGE, for every mode
 */
export function decodeSettings(blob) {
  if (blob.length < BLOB_SIZE) throw new Error(`Settings are ${blob.length} bytes, expected ${BLOB_SIZE}.`);
  if (blob[0] !== LAYOUT_VERSION && blob[0] !== OLD_LAYOUT_VERSION) throw new Error(`Unknown settings layout ${blob[0]}. Update this page.`);
  const modes = [];
  for (let m = 0; m < blob[1] && m < MAX_MODES; m++) {
    const b = blob.subarray(HEADER_SIZE + m * MODE_SIZE, HEADER_SIZE + (m + 1) * MODE_SIZE);
    const scales = [];
    for (let s = 0; s < b[0] && s < MAX_SCALES; s++) {
      scales.push([...b.subarray(MODE_SCALES_AT + s * SCALE_NOTES, MODE_SCALES_AT + (s + 1) * SCALE_NOTES)]);
    }
    modes.push({ scales, defaultScale: b[1], sensitivity: b[2], bodyTracking: b[3] === 1, inputDucking: b[4] === 1, pumpSize: b[5] });
  }
  const bendRange = blob[0] === OLD_LAYOUT_VERSION ? DEFAULT_BEND_RANGE : blob[5];
  return { modes, currentMode: blob[2], midiChannel: blob[3], clockSync: blob[4] === 1, bendRange };
}

export function encodeSettings(settings) {
  const problem = checkSettings(settings);
  if (problem) throw new Error(problem);
  const blob = new Uint8Array(BLOB_SIZE);
  blob[0] = LAYOUT_VERSION;
  blob[1] = settings.modes.length;
  blob[2] = settings.currentMode;
  blob[3] = settings.midiChannel;
  blob[4] = settings.clockSync ? 1 : 0;
  blob[5] = settings.bendRange;
  settings.modes.forEach((mode, m) => {
    const at = HEADER_SIZE + m * MODE_SIZE;
    blob[at] = mode.scales.length;
    blob[at + 1] = mode.defaultScale;
    blob[at + 2] = mode.sensitivity;
    blob[at + 3] = mode.bodyTracking ? 1 : 0;
    blob[at + 4] = mode.inputDucking ? 1 : 0;
    blob[at + 5] = mode.pumpSize;
    mode.scales.forEach((notes, s) => blob.set(notes, at + MODE_SCALES_AT + s * SCALE_NOTES));
  });
  return blob;
}

/** What's wrong with the settings, as the firmware checks them, or "" */
export function checkSettings(settings) {
  const { modes, currentMode, midiChannel, bendRange } = settings;
  if (!Array.isArray(modes) || modes.length < 1 || modes.length > MAX_MODES) return `Audrey takes 1 to ${MAX_MODES} modes.`;
  if (!Number.isInteger(currentMode) || currentMode < 0 || currentMode >= modes.length) return "The current mode isn't one of the modes.";
  if (!Number.isInteger(midiChannel) || midiChannel < 0 || midiChannel > 16) return "The MIDI channel is 1 to 16, or all.";
  if (!Number.isInteger(bendRange) || bendRange < 0 || bendRange > MAX_BEND_RANGE) return `The pitch bend range is 0 to ${MAX_BEND_RANGE} semitones.`;
  for (const mode of modes) {
    const problem = checkMode(mode);
    if (problem) return problem;
  }
  return "";
}

function checkMode({ scales, defaultScale, sensitivity, pumpSize }) {
  if (!Array.isArray(scales) || scales.length < 1 || scales.length > MAX_SCALES) return `A mode takes 1 to ${MAX_SCALES} scales.`;
  if (!Number.isInteger(defaultScale) || defaultScale < 0 || defaultScale >= scales.length) return "The first scale isn't one of the mode's scales.";
  if (!Number.isInteger(sensitivity) || sensitivity < 0 || sensitivity >= SENSITIVITIES.length) return "Unknown pressure sensitivity.";
  if (!Number.isInteger(pumpSize) || pumpSize < 0 || pumpSize >= PUMP_SIZES.length) return "Unknown pump size.";
  for (const notes of scales) {
    if (notes.length !== SCALE_NOTES) return `A scale has ${SCALE_NOTES} notes.`;
    if (notes.some(n => !Number.isInteger(n) || n < MIN_NOTE || n > MAX_NOTE)) {
      return `Scale notes are ${noteName(MIN_NOTE)} to ${noteName(MAX_NOTE)}.`;
    }
  }
  return "";
}

/** A deep copy */
export function cloneSettings(settings) {
  return { ...settings, modes: settings.modes.map(cloneMode) };
}

export function cloneMode(mode) {
  return { ...mode, scales: mode.scales.map(s => [...s]) };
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
  async setSettings(settings) {
    return this._store(CMD.set, encodeSettings(settings));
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
  maxPayload: 128,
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
