// SPDX-License-Identifier: MIT
// The browser installer against a pretend module: node tests/installer.mjs DATA PROGRAM LOG
// LOG gets every byte it sends; tests/installer.py makes the same from tools/brains_install.py and compares.
import { readFileSync, writeFileSync } from "node:fs";
import { install, SerialLink } from "../docs/js/brainsota.js";
const [flash, program] = process.argv.slice(2, 4).map((f) => new Uint8Array(readFileSync(f)));
const ID = [0x79, 0x0e, ...Buffer.from("BE_P0E6H_BOOT8"), 0x79];
// a Web Serial port, answers arriving in pieces as USB's do; dies after `after` writes
function port(sent, after = Infinity) {
  let feed, n = 0, state = 0;
  const readable = new ReadableStream({ start(c) { feed = c; } });
  const say = (b) => { for (let i = 0; i < b.length; i += 7) feed.enqueue(Uint8Array.from(b.slice(i, i + 7))); };
  const writable = new WritableStream({ write(b) {
    if (++n > after) { feed.error(new Error("unplugged")); throw new Error("unplugged"); }
    sent.push(...b);
    if (state === 0 && b[0] === 0xaa) say(ID); else if (state === 0 && b[0] === 0x02) say([0x79, 1, 4, 0x21, 0x79]);
    else { state = state === 0 && b[0] === 0x31 ? 1 : state === 1 ? 2 : 0; say([0x79]); }
  } });
  return { readable, writable, open: async () => {}, close: async () => {} };
}
const sent = [], link = await SerialLink.open(port(sent));
let last = 0;
await install(link, flash, program, (r) => { if (r.part) last = r.part; }, 0);
await link.close();
writeFileSync(process.argv[4], Uint8Array.from(sent));
if (last !== 1) throw new Error("did not reach the end");
for (const [after, erased] of [[1, false], [3, false], [5, true], [900, true]]) {
  const l = await SerialLink.open(port([], after)); let e = null;
  try { await install(l, flash, program, undefined, 0); } catch (x) { e = x; }
  await l.close();
  if (!e || (e.erased !== undefined && e.erased !== erased)) throw new Error(`unplugged after ${after}: ${e}`);
}
console.log("ok   browser installer: whole install, and unplugged at four places");
