// SPDX-License-Identifier: MIT
// The BRAINS' USB update, as tools/brains_install.py does it (sequence and 32-byte blocks after rj1804/brainsoup).
// Every command, address and block waits for the module's answer. The loader itself is never written.
// link: { write(Uint8Array), read(n, seconds) -> Uint8Array, shorter if the time is up }
export const FLASH_AT = 0x90040000, PROGRAM_AT = 0x24000000, FLASH_MAX = 0x1C0000, PROGRAM_SIZE = 0x40040, BLOCK = 32;
export const USB = { usbVendorId: 0x1397, usbProductId: 0x123c };
const ACK = 0x79;
const xor = (b) => b.reduce((a, x) => a ^ x, 0);
const hex = (b) => [...b].map((x) => x.toString(16).padStart(2, "0")).join("") || "nothing";
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));

export class InstallError extends Error {
  constructor(message, erased) { super(message); this.erased = erased; }
}
export function checkFiles(flash, program) {
  if (program.length !== PROGRAM_SIZE) throw new InstallError(`The program file should be ${PROGRAM_SIZE} bytes; this one is ${program.length}.`, false);
  if (!flash.length || flash.length > FLASH_MAX || flash.length % 4) throw new InstallError("The data file does not have a size the module takes.", false);
}
// report({stage: "identify" | "erase" | "settle" | "write" | "start", part: 0 .. 1, left: seconds})
export async function install(link, flash, program, report = () => {}, settle = 60) {
  checkFiles(flash, program);
  let erased = false;
  const step = async (data, expect, what, t = 5) => {
    await link.write(Uint8Array.from(data));
    const r = await link.read(expect.length, t);
    if (r.length !== expect.length || expect.some((x, i) => r[i] !== x))
      throw new InstallError(`Stopped at ${what}: the module answered ${hex(r)}.`, erased);
  };
  report({ stage: "identify" });
  await step([0xaa, 0x55], [ACK, 0x0e, ...new TextEncoder().encode("BE_P0E6H_BOOT8"), ACK], "identifying the module");
  await step([0x7f], [ACK], "the first contact");
  await step([0x02, 0xfd], [ACK, 1, 4, 0x21, ACK], "the chip's number");
  report({ stage: "erase" });
  await step([0x44, 0xbb], [ACK], "the erase command");
  erased = true;
  await step([0xff, 0xff, 0], [ACK], "erasing", 40);
  for (let left = settle; left > 0; left--) { report({ stage: "settle", left }); await sleep(1); }
  const total = flash.length + program.length;
  let done = 0;
  for (const [base, img] of [[FLASH_AT, flash], [PROGRAM_AT, program]]) {
    for (let o = 0; o < img.length; o += BLOCK) {
      const c = img.subarray(o, o + BLOCK), at = base + o, w = `address ${at.toString(16)}`;
      const a = [(at >>> 24) & 255, (at >>> 16) & 255, (at >>> 8) & 255, at & 255], d = [c.length - 1, ...c];
      await step([0x31, 0xce], [ACK], w);
      await step([...a, xor(a)], [ACK], w);
      await step([...d, xor(d)], [ACK], w, 15);
      done += c.length;
      report({ stage: "write", part: done / total });
    }
  }
  report({ stage: "start" });
  try { await link.write(Uint8Array.of(0x21, 0xde)); await link.read(1, 3); }
  catch { /* the module may leave USB before its answer is read: everything written was acknowledged */ }
}

export class SerialLink {
  static async open(port) {
    await port.open({ baudRate: 115200, bufferSize: 4096 });
    const l = new SerialLink();
    l.port = port; l.buf = []; l.wake = null; l.gone = null;
    l.writer = port.writable.getWriter(); l.reader = port.readable.getReader();
    l.pump = (async () => {
      try { for (;;) { const { value, done } = await l.reader.read(); if (done) break; l.buf.push(...value); l.wake?.(); } }
      catch (e) { l.gone = e; }
      l.gone ||= new Error("closed"); l.wake?.();
    })();
    return l;
  }
  async write(b) { await this.writer.write(b); }
  async read(n, t) {
    if (this.buf.length < n && !this.gone) await new Promise((res) => {
      const timer = setTimeout(end, t * 1000), self = this;
      function end() { clearTimeout(timer); self.wake = null; res(); }
      this.wake = () => { if (this.buf.length >= n || this.gone) end(); };
    });
    return Uint8Array.from(this.buf.splice(0, n));
  }
  async close() {
    try { await this.reader.cancel(); } catch { /* gone */ }
    await this.pump;
    for (const f of [() => this.reader.releaseLock(), () => this.writer.releaseLock(), () => this.port.close()]) try { await f(); } catch { /* gone */ }
  }
}
