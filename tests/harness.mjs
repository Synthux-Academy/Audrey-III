// Starts build/harness (the firmware's settings service on the host) behind a fake
// Web Serial port. flashFile: its flash, kept between runs, so a run is a power cycle.
import { spawn } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import assert from "node:assert/strict";

export function startHarness(flashFile, env = {}) {
  const HARNESS = process.env.HARNESS;
  assert.ok(HARNESS, "HARNESS must point to the built harness, use run.sh");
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

  return {
    port,
    /** Waits for the harness to exit (after EXIT); resolves to how often it applied settings. */
    async exited() {
      const code = await exited;
      assert.equal(code, 0, `harness exited with ${code}: ${stderr}`);
      return Number(/applied (\d+)/.exec(stderr)?.[1]);
    },
  };
}

/** Runs body(flashFile) with a fresh, blank flash. */
export function withFlash(body) {
  return async () => {
    const dir = mkdtempSync(join(tmpdir(), "audrey-flash-"));
    try { await body(join(dir, "flash.bin")); } finally { rmSync(dir, { recursive: true, force: true }); }
  };
}
