// SPDX-License-Identifier: MIT
// BRAINIAC FX's install page: the module in update mode over Web Serial (brainsota.js).
import { install, checkFiles, SerialLink, InstallError, USB } from "./brainsota.js";
const $ = (id) => document.getElementById(id);
const say = (text, kind = "", detail = "") => { $("status").textContent = text; $("status").className = "status " + kind; $("detail").textContent = detail; };
const guard = (e) => { e.preventDefault(); e.returnValue = ""; };
let files = null, own = null, busy = false;

const refresh = () => {
  $("install").disabled = busy || !files || !$("agree").checked || !navigator.serial;
  $("owninstall").disabled = busy || !own || !$("agree").checked || !navigator.serial;
};
const bar = (part) => { $("bar").hidden = part === null; if (part !== null) $("bar").firstElementChild.style.width = `${(part * 100).toFixed(1)}%`; };

async function load() {
  if (!navigator.serial) { say("This browser cannot reach the module", "bad", "Use Chrome, Edge or Opera on a computer. Safari, Firefox and phones cannot."); return; }
  try {
    const v = await (await fetch("firmware/latest.json", { cache: "no-store" })).json();
    const get = async (f) => {
      const r = await fetch(`firmware/${f.file}?v=${f.sha256.slice(0, 10)}`);
      if (!r.ok) throw new Error(`${f.file}: ${r.status}`);
      const b = new Uint8Array(await r.arrayBuffer());
      const h = [...new Uint8Array(await crypto.subtle.digest("SHA-256", b))].map((x) => x.toString(16).padStart(2, "0")).join("");
      if (h !== f.sha256) throw new Error(`${f.file} arrived damaged`);
      return b;
    };
    files = { flash: await get(v.data), program: await get(v.program), name: `BRAINIAC FX build ${v.build}` };
    checkFiles(files.flash, files.program);
    say("Ready", "", `${files.name} is loaded and checked. Put the module in update mode, then press Install.`);
  } catch (e) { files = null; say("The firmware did not load", "bad", `${e.message}. Reload this page to try again.`); }
  refresh();
}

async function run(f) {
  let port, link, lock = null;
  try { port = await navigator.serial.requestPort({ filters: [USB] }); }
  catch { say("No module chosen", "", "If the list was empty, the module is not in update mode: switch the rack off, hold both buttons and switch it on."); return; }
  busy = true; refresh();
  window.addEventListener("beforeunload", guard);
  try {
    try { lock = await navigator.wakeLock?.request("screen"); } catch { /* the screen may sleep */ }
    link = await SerialLink.open(port);
    let shown = -1;
    await install(link, f.flash, f.program, (r) => {
      if (r.stage === "identify") say("Finding the module…");
      if (r.stage === "erase") say("Erasing…", "", "Leave the cable and the rack's power alone.");
      if (r.stage === "settle") say(`Waiting ${r.left} s`, "", "The module needs a minute after erasing. Leave the cable and the rack's power alone.");
      if (r.stage === "write" && Math.floor(r.part * 200) !== shown) {
        shown = Math.floor(r.part * 200); bar(r.part);
        say(`Installing: ${Math.floor(r.part * 100)}%`, "", "Leave the cable and the rack's power alone.");
      }
    });
    say("Done", "ok", `${f.name} is on the module, which restarts by itself.`);
  } catch (e) {
    const erased = e instanceof InstallError ? e.erased : true;
    say("Stopped", "bad", (e instanceof InstallError ? e.message : `The connection was lost or could not be opened (${e.message}).`) + "\n" + (erased
      ? "The module may be without a firmware now. Its loader is untouched: switch the rack off, hold both buttons, switch it on, and install again."
      : "Nothing was written. Switch the rack off, hold both buttons, switch it on, and try again."));
  } finally {
    bar(null);
    await link?.close();
    try { await lock?.release(); } catch { /* released */ }
    window.removeEventListener("beforeunload", guard);
    busy = false; refresh();
  }
}

async function pick() {
  own = null; $("owninfo").textContent = "";
  const d = $("datafile").files[0], p = $("programfile").files[0];
  if (d && p) try {
    const f = { flash: new Uint8Array(await d.arrayBuffer()), program: new Uint8Array(await p.arrayBuffer()), name: "The firmware you chose" };
    checkFiles(f.flash, f.program); own = f;
    $("owninfo").textContent = "Both files have the right sizes.";
  } catch (e) { $("owninfo").textContent = e.message; }
  refresh();
}
$("agree").addEventListener("change", refresh);
$("install").addEventListener("click", () => run(files));
$("owninstall").addEventListener("click", () => { $("status").scrollIntoView({ block: "center" }); run(own); });
for (const id of ["datafile", "programfile"]) $(id).addEventListener("change", pick);
load();
