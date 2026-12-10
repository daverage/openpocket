// SPDX-License-Identifier: GPL-3.0-only
// OpenPocket — the hosted simulator (tools/sim.mjs, docs/SIMULATOR.md) driven over its HTTP API: footswitches, knobs,
// the screen, the state, SysEx, the flash file that survives a restart, and the virtual Web MIDI shim carrying the real
// editor (docs/pxedit.js) and installer (docs/pxota.js) code. No browser, no hardware; needs a C compiler.
//   node tests/test_sim.mjs
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
// the version the simulated pedal reports (tests/edsim.c: OP_VERSION)
const VER = /#define OP_VERSION "v(\d+)"/.exec(readFileSync(new URL("edsim.c", import.meta.url), "utf8"))[1];
import { createContext, runInContext } from "node:vm";
import { fileURLToPath } from "node:url";
import { startSim } from "../tools/sim.mjs";
import { Editor, VALVE_ACTION, WHAMMY_ACTION } from "../docs/pxedit.js";
import { Updater } from "../docs/pxota.js";
import { PxEngine, presetBytes } from "../tools/sim/px-engine.js";
import { engineModule, run } from "../tools/sim/render.mjs";

const ROOT = fileURLToPath(new URL("..", import.meta.url));
const TMP = mkdtempSync(join(tmpdir(), "opsim-"));
let failed = 0;
const ok = (c, what) => { console.log(`${what.padEnd(76)} ${c ? "ok" : "FAIL"}`); if (!c) failed++; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
globalThis.localStorage = { getItem: () => null, setItem: () => {} };

const flash = join(TMP, "flash.bin");
let sim = await startSim({ port: 0, flash });
const get = async (path) => (await fetch(sim.url + path)).json();
const post = async (path, body) => fetch(sim.url + path, { method: "POST", body });
const act = async (path, body) => { const r = await post(path, body); assert.equal(r.status, 200, `${path}: ${await r.clone().text()}`); return r.json(); };
const state = () => get("/api/state");
const bad = async (path, status, what) => ok((await post(path)).status === status, what);
const png = async (path = "/api/screen.png") => Buffer.from(await (await fetch(sim.url + path)).arrayBuffer());

// ---- 1. the pedal: a port, a state, the real catalogue ----
let info = await get("/api/info");
ok(info.kind === "pedal" && info.port === "YAFX" && info.controls.includes("fs_up"), `info: ${info.kind} on port "${info.port}"`);
let s = await state();
ok(s.slot === 0 && s.name === "CLEAN COMP" && s.mode === "chain" && s.saved === 0 && s.dirty === 0, `state: slot 1 "${s.name}", chain page, factory sound`);
ok(s.preset.p.length === 10 && s.preset.order.length === 10 && s.dsp.load === 42 && s.writes_ok === 1, "state: 10 blocks, the DSP load, flash writes allowed");

// ---- 2. footswitches and the screen ----
const shot0 = await png("/api/screen.rgb565"), f0 = s.frame;
ok(shot0.length === 240 * 240 * 2, "screen.rgb565: 240 x 240 x 2 bytes");
await act("/api/press/fs_up");
s = await state();
const shot1 = await png("/api/screen.rgb565");
ok(s.slot === 1 && s.name === "STUDIO CLEAN" && s.last_press === "fs_up" && s.presses === 1, `footswitch up: slot 2 "${s.name}"`);
ok(s.frame !== f0 && !shot0.equals(shot1), "the screen was redrawn (frame counter and pixels changed)");
const p = await png("/api/screen.png?scale=2");
ok(p.subarray(1, 4).toString() === "PNG" && p.readUInt32BE(16) === 480 && p.readUInt32BE(20) === 480, "screen.png?scale=2: a 480 x 480 PNG");
await act("/api/press/fs_dn");
ok((await state()).slot === 0, "footswitch down: back to slot 1");

// ---- 3. block buttons, the knob, the pages ----
await act("/api/press/mod");
s = await state();
ok(s.mode === "block" && s.block === 6, "MOD button: the MOD page");
await act("/api/knob/1");                    // (down the page from MODEL: the first setting)
await act("/api/press/push");
s = await state();
ok(s.mode === "edit", "knob + PUSH: editing the MOD's first setting");
const gain = s.preset.p[6][0];
await act("/api/knob/8");
s = await state();
ok(s.preset.p[6][0] === Math.min(100, gain + 8) && s.dirty === 1, `knob x8: RATE ${gain} -> ${s.preset.p[6][0]}, the sound is edited`);
await act("/api/knob/-3?fast");
ok((await state()).preset.p[6][0] === Math.max(0, s.preset.p[6][0] - 15), "knob counterclockwise, fast: steps of 5");
await act("/api/press/home");
ok((await state()).mode === "chain", "HOME: back to the chain");
await act("/api/press/dpush");
ok((await state()).mode === "move", "double click PUSH: MOVE");
await act("/api/press/home");
await act("/api/press/home_long");
await act("/api/tuner/110");
await sleep(50);
s = await state();
ok(s.mode === "tuner" && s.tuner_hz === 110, "hold HOME: the tuner, hearing 110 Hz");
await act("/api/press/home");
await act("/api/volume/55");
await act("/api/battery/3640/0");
s = await state();
ok(s.mode === "chain" && s.volume === 55 && s.battery_mv === 3640, "any control leaves the tuner; volume and battery are set");
await act("/api/press/feet");
ok((await state()).mode === "tuner", "both footswitches: the tuner (v42)");
await act("/api/press/feet");
ok((await state()).mode === "chain", "both footswitches again leave it");
await act("/api/press/home");
s = await state();
ok(s.mode === "list" && s.slot === 0, "HOME on PLAY: the preset list (v42)");
await act("/api/knob/2");
ok((await state()).slot === 0, "the knob browses the list without loading");
await act("/api/press/push");
s = await state();
ok(s.mode === "chain" && s.slot === 2, "PUSH loads the preset shown");
await act("/api/press/fs_dn"); await act("/api/press/fs_dn");
s = await state();
ok(s.slot === 0 && s.dirty === 1, "back on slot 1 by foot: its unsaved RATE edit is back (v42)");
await act("/api/press/fx_long");
ok((await state()).mode === "midi", "hold FX: the MIDI page");
await act("/api/press/home");

// ---- 3b. buttons held down, timed as the firmware times them ----
const held = async () => (await state()).held;
await act("/api/down/fs_up");
s = await state();
ok(s.slot === 1 && s.held.join() === "fs_up", "a footswitch acts when it goes down, and is reported held");
await act("/api/up/fs_up");
ok((await state()).slot === 1 && (await held()).length === 0, "its release does nothing more");
await act("/api/down/fs_dn"); await act("/api/down/fs_up");
s = await state();
ok(s.slot === 1 && s.mode === "tuner" && s.held.length === 2, "both footswitches together: the first one's step taken back, the tuner (v42)");
await act("/api/up/fs_dn"); await act("/api/up/fs_up");
await act("/api/down/fs_up"); await act("/api/down/fs_dn"); await act("/api/up/fs_up"); await act("/api/up/fs_dn");
s = await state();
ok(s.slot === 1 && s.mode === "chain", "both again: out of the tuner, on the same preset");
await act("/api/down/fs_dn"); await act("/api/up/fs_dn"); await sleep(200); await act("/api/down/fs_up"); await act("/api/up/fs_up");
ok((await state()).slot === 1 && (await state()).mode === "chain", "footswitches 200 ms apart: two presses");
await act("/api/press/amp");
await act("/api/down/home");
ok((await state()).mode === "block", "HOME does nothing yet while it is down");
await act("/api/up/home");
ok((await state()).mode === "chain", "HOME acts at a short release");
await act("/api/down/home");
{   // Poll until the 0.7 s hold registers.
  let m = "chain";
  for (let t = 0; t < 1300 && m !== "tuner"; t += 25) { await sleep(25); m = (await state()).mode; }
  ok(m === "tuner", `HOME held 0.7 s: the tuner, before the release (${m})`);
}
await act("/api/up/home");
s = await state();
ok(s.mode === "tuner" && s.held.length === 0, "the release of that hold leaves the tuner open");
await act("/api/down/home");
await sleep(760);
await act("/api/up/home");
ok((await state()).mode === "global", "HOME held again on the tuner opens Global");
await act("/api/press/push");   // Output EQ, select the first band
await act("/api/press/push");
await act("/api/knob/3");
ok((await state()).global.eq[0] === 27, "Global EQ applies live before saving");
await act("/api/press/home");   // back to the list
const setGlobal = async (detents) => {
  await act("/api/knob/1");
  await act("/api/press/push");
  await act(`/api/knob/${detents}`);
  await act("/api/press/push");
};
await setGlobal(2);  // HPF: 25 Hz
await setGlobal(3);  // Limiter: -2 dB
await setGlobal(2);  // v107 Leveller: +3 dB
await setGlobal(1);  // Tuner lights: strobe
await setGlobal(-1); // Button lights: off
const appliedGlobal = (await state()).global;
ok(appliedGlobal.hpf === 25 && appliedGlobal.lim === 4 && appliedGlobal.lvl === 4 && appliedGlobal.lights === 6,
   "Global HPF, limiter, leveller and lights apply live");
ok(!existsSync(flash), "Global knob edits do not write flash");
await act("/api/press/home");
ok((await state()).mode === "chain" && existsSync(flash), "HOME exits Global and commits the settings without saving a preset");
await act("/api/press/home_long"); await act("/api/press/home_long");
await act("/api/knob/7"); await act("/api/press/push");
ok((await state()).mode === "diag", "Diagnostics opens from the Global list");
await act("/api/down/fx");
ok((await state()).mode === "diag", "FX acts at its release");
await act("/api/up/fx");
ok((await state()).mode === "chain", "any button leaves the diagnostics");
await act("/api/down/push");
await sleep(860);
ok((await state()).mode === "save", "PUSH held 0.8 s: the save page");
await act("/api/up/push");
ok((await state()).mode === "save", "the release of that hold stays on the save page");
await act("/api/press/home");
const click = async () => { await act("/api/down/push"); await act("/api/up/push"); };
await click();
ok((await state()).mode === "block", "one click of PUSH on the chain opens the block at once (v42)");
await act("/api/press/home");
await click(); await click();
ok((await state()).mode === "move", "two clicks within 350 ms: MOVE");
await act("/api/press/home");

// v48: STOMP mode (hold CAB), footswitches assigned by holding one and pressing a block button, BYPASS
{
  const slot0 = (await state()).slot;
  await act("/api/down/cab"); await sleep(860); await act("/api/up/cab");
  let t = await state();
  ok(t.stomp === 1 && t.mode === "chain", "CAB held 0.8 s: STOMP mode, still on PLAY");
  await act("/api/down/cab"); await act("/api/up/cab");
  ok((await state()).mode === "block" && (await state()).block === 2, "a short CAB press still opens its page, OCTAVE (at its release)");
  await act("/api/press/home");
  const amp0 = (await state()).preset.on[3];   // (v70: the AMP button is SYNTH)
  await act("/api/down/fs_dn"); await act("/api/down/amp"); await act("/api/up/amp"); await act("/api/up/fs_dn");
  t = await state();
  ok(t.fs[0] === 3 && t.preset.on[3] === amp0 && t.slot === slot0, "hold the left footswitch + AMP: it switches SYNTH (its own press taken back, no preset change)");
  ok(t.dirty === 1, "an assignment is an edit of the preset");
  await act("/api/press/fs_dn");
  ok((await state()).preset.on[3] === 1 - amp0 && (await state()).slot === slot0, "the left footswitch: SYNTH on / off, the preset stays");
  await act("/api/press/fs_dn");
  await act("/api/down/fs_up");
  for (let i = 0; i < 12; i++) { await act("/api/down/fx"); await act("/api/up/fx"); }   // the 10 blocks, then BYP
  await act("/api/up/fs_up");
  t = await state();
  ok(t.fs[1] === 12, "hold the right footswitch + FX twelve times: Valve, every block, then BYPASS");
  await act("/api/press/fs_up");
  ok((await state()).bypass === 1 && (await state()).dsp.bypass === 0, "the right footswitch: BYPASS on (the user's, not the overload's)");
  // v114: BYPASS fills the play screen with the alert colour (firmware/ui.h ui_byp_draw); leaving it redraws the page
  const alertAt = async () => {   // the corners and the top centre, polled until the screen settles
    for (let i = 0; i < 20; i++) {
      const b = await png("/api/screen.rgb565"), px = (x, y) => b.readUInt16LE((y * 240 + x) * 2), px2 = (x, y) => b.readUInt16BE((y * 240 + x) * 2);
      const pts = [[2, 2], [237, 2], [120, 10], [2, 237], [237, 237]];
      const n = pts.filter(([x, y]) => px(x, y) === 0xB000 || px2(x, y) === 0xB000).length;
      if (n === pts.length || (i > 4 && n === 0)) return n === pts.length;
      await sleep(50);
    }
    return null;
  };
  ok(await alertAt() === true, "BYPASS on: the full-screen BYPASSED page");
  await act("/api/press/fs_up");
  ok((await state()).bypass === 0, "and off again");
  ok(await alertAt() === false, "BYPASS off: the play page is back");
  await act("/api/down/fs_dn"); await act("/api/down/fs_up"); await act("/api/up/fs_dn"); await act("/api/up/fs_up");
  t = await state();
  ok(t.mode === "tuner" && t.preset.on[3] === amp0, "both footswitches in STOMP mode: the tuner, the first one's toggle taken back");
  await act("/api/press/home");
  await act("/api/press/cab_long");
  ok((await state()).stomp === 0, "CAB held again: PATCH mode");
  await act("/api/press/fs_up");
  ok((await state()).slot === (slot0 + 1) % 52, "PATCH mode: the footswitch changes the preset again");
  await act("/api/press/fs_dn");
}
{
  for (let i = 0; i < 6 && (await state()).mode !== "valve"; i++) await act("/api/press/fx");
  const before = (await state()).preset;
  ok((await state()).mode === "valve", "FX cycles to the Valve input page");
  await act("/api/knob/2");
  await act("/api/press/push");
  const after = (await state()).preset;
  ok(after.valveDrive === Math.min(100, before.valveDrive + 2) && after.valveOn !== before.valveOn, "Valve page: turn PARA for Drive, press to toggle");
  await act("/api/press/fx");
  await act("/api/knob/2");
  const level = (await state()).preset;
  ok(level.valveLevel === Math.min(48, after.valveLevel + 2) && level.valveDrive === after.valveDrive, "Valve page: FX selects Level for PARA");
  await act("/api/press/home");
}
const k0 = (await state()).knob;
await act("/api/knob/3");
ok((await state()).knob === k0 + 3, "the state counts the knob's detents");
await bad("/api/down/push_long", 400, "only a button goes down: a gesture is refused");
await bad("/api/up/bogus", 400, "an unknown button is refused");
await act("/api/up/fs_up");
ok(true, "the release of a button that is not down is harmless");
await act("/api/press/fs_dn");

// ---- 4. save: the flash file, then a new session on it ----
await act("/api/press/push_long");
ok((await state()).mode === "save", "hold PUSH: the save page");
await act("/api/knob/4");
await act("/api/press/push");
s = await state();
ok(s.mode === "chain" && s.slot === 4 && s.saved === 1 && s.dirty === 0, "PUSH: saved into slot 5, now the current slot");
await sleep(100);
const dumped = Buffer.from(await (await fetch(sim.url + "/api/flash")).arrayBuffer());
ok(dumped.length === 0x100000 && existsSync(flash) && readFileSync(flash).equals(dumped), "the flash file holds the saved preset (GET /api/flash is the same)");
const saved = s.preset;
await sim.close();
sim = await startSim({ port: 0, flash });
s = await state();
ok(s.slot === 4 && s.saved === 1 && JSON.stringify(s.preset) === JSON.stringify(saved), "a restart on the same flash file: the session is as it was");
ok(JSON.stringify(s.global) === JSON.stringify(appliedGlobal), "Global settings persist after a simulator restart");
await act("/api/reset");
s = await state();
ok(s.slot === 0 && s.saved === 0 && !existsSync(flash), "reset: a blank flash, the factory presets, the file gone");

// ---- 5. bad requests ----
await bad("/api/press/bogus", 400, "an unknown control is refused");
await bad("/api/volume/500", 400, "a volume out of range is refused");
await bad("/api/knob/x", 400, "a knob step that is not a number is refused");
ok((await fetch(sim.url + "/api/press/fs_up")).status === 405, "a control needs POST");
ok((await fetch(sim.url + "/site/../tools/sim.mjs")).status === 404 && (await fetch(sim.url + "/site/%2e%2e/Makefile")).status === 404, "/site/ serves docs/ only");

const served = async (path, type) => { const r = await fetch(sim.url + path); return r.status === 200 && r.headers.get("content-type") === type; };
ok(await served("/", "text/html; charset=utf-8") && await served("/plain", "text/html; charset=utf-8") && await served("/sim/pedal-input.js", "text/javascript; charset=utf-8"), "/ is the pedal, /plain the plain control page, and the input module is served");

// ---- 6. SysEx over HTTP (docs/EDITOR-PROTOCOL.md) ----
let r = await act("/api/sysex", "f0 7d 4f 50 01 f7");
const b = Buffer.from(r.reply, "hex");
ok(b[4] === 1 && b.toString("latin1").includes(`v${VER}`) && b.toString("latin1").includes(`PocketX_9${VER}`), `sysex INFO: the editor protocol answers (v${VER}, PocketX_9${VER})`);
r = await act("/api/sysex?timeout=100", "f0 7d 4f 50 7e f7");
ok(r.reply === null, "sysex: a request the pedal does not understand gets no reply");
r = await act("/api/sysex", JSON.stringify([0xF0, 0x7D, 0x4F, 0x50, 0x06, 3, 0, 0, 91, 0xF7]));   // SET SYNTH parameter 0 = 91
s = await state();
ok(s.preset.p[3][0] === 91 && s.dirty === 1, "sysex SET (a JSON array body): SYNTH's first setting = 91, seen in /api/state");

// ---- 7. the virtual Web MIDI: the shim, then the real editor code on it ----
async function openShim(url) {
  const sandbox = {
    document: { currentScript: { src: `${url}/sim/webmidi-shim.js` } }, navigator: {}, fetch, console, Uint8Array, DOMException, URL,
    EventSource: class {                              // the browser's EventSource, over fetch (Node has none before 22)
      constructor(u) {
        this.l = new Map(); this.ctl = new AbortController();
        fetch(u, { signal: this.ctl.signal }).then(async (res) => {
          let buf = "";
          for await (const c of res.body) {
            buf += Buffer.from(c).toString("utf8");
            for (let i; (i = buf.indexOf("\n\n")) >= 0;) {
              const blk = buf.slice(0, i); buf = buf.slice(i + 2);
              const ev = /^event: (.*)$/m.exec(blk), data = /^data: (.*)$/m.exec(blk);
              if (ev) for (const f of this.l.get(ev[1]) || []) f({ data: data ? data[1] : "" });
            }
          }
        }).catch(() => { });
      }
      addEventListener(n, f, o) { const fn = o && o.once ? (e) => { this.l.get(n).delete(fn); f(e); } : f; (this.l.get(n) || this.l.set(n, new Set()).get(n)).add(fn); }
      close() { this.ctl.abort(); }
    },
  };
  createContext(sandbox);
  runInContext(readFileSync(join(ROOT, "tools/sim/webmidi-shim.js"), "utf8"), sandbox);
  return sandbox;
}
let shim = await openShim(sim.url);
let access = await shim.navigator.requestMIDIAccess({ sysex: true });
ok(access.inputs.size === 1 && access.outputs.size === 1 && [...access.inputs.values()][0].name === "YAFX", "shim: requestMIDIAccess gives one input and one output, \"YAFX\"");
const ed = new Editor(access);
const inf = await ed.connect();
ok(inf && inf.version === `v${VER}` && inf.identity === `PocketX_9${VER}`, "editor (pxedit.js) over the shim: INFO");
const cat = await ed.catalog();
ok(cat.blocks.length === 10 && cat.blocks[3].label === "SYN", "editor: the catalogue");
await ed.setParam(3, 1, 33);
s = await state();
ok(s.preset.p[3][1] === 33, "editor: SET reaches the simulated pedal (seen in /api/state)");
await act("/api/press/fs_up");
const st = await ed.state();
ok(st.slot === s.slot + 1, "editor: STATE follows a footswitch pressed over HTTP");
{
  const pitch = cat.blocks.findIndex((block) => block.label === "PIT");
  const whammy = cat.blocks[pitch].types.findIndex((type) => type.name === "WHAMMY");
  for (let b = 0; b < cat.blocks.length; b++) await ed.setOn(b, b === pitch);
  await ed.setOn(VALVE_ACTION, false);
  await ed.setType(pitch, whammy);
  for (const [param, value] of [[0, 100], [1, 100], [2, 0]]) await ed.setParam(pitch, param, value);
  const fs = await ed.footswitch({ left: WHAMMY_ACTION, right: 15, stomp: true, gestures: [16, 16, 15, 15] });
  const idle = await state();
  ok(ed.hasMomentaryWhammy && fs.left === WHAMMY_ACTION && idle.whammyUnison && idle.preset.p[pitch][0] === 100,
    "momentary Whammy: assigned and dry at rest, with +12 stored as SHIFT");

  const engine = new PxEngine(engineModule());
  const tone = Float32Array.from({ length: 25600 }, (_, i) => 0.1 * Math.sin(2 * Math.PI * i / 200));
  const play = ({ preset, whammyUnison }) => {
    engine.preset(presetBytes(preset, whammyUnison));
    const samples = run(engine, tone);
    let cycles = 0;
    for (let i = 12801; i < samples.length; i++) if (samples[i - 1] <= 0 && samples[i] > 0) cycles++;
    return cycles;
  };
  const atRest = play(idle);
  await act("/api/press/fs_dn");
  ok((await state()).whammyUnison, "momentary Whammy: a simulated tap leaves the pitch at rest");
  await act("/api/down/fs_dn");
  const pressed = await state();
  const underfoot = play(pressed);
  await sleep(750);
  const heldState = await state();
  ok(!pressed.whammyUnison && underfoot >= 126 && underfoot <= 130 && atRest >= 63 && atRest <= 65 &&
      !heldState.whammyUnison && heldState.mode !== "tuner", "momentary Whammy: press slides an octave and long hold sustains it");
  await act("/api/up/fs_dn");
  const released = await state();
  ok(released.whammyUnison && Math.abs(play(released) - atRest) <= 1 && released.preset.p[pitch][0] === 100,
    "momentary Whammy: release returns to unison without editing SHIFT");
  await act("/api/down/fs_dn");
  await ed.save(released.slot);
  await ed.select(released.slot);
  const reloaded = await state();
  await act("/api/up/fs_dn");
  ok(reloaded.whammyUnison && reloaded.preset.p[pitch][0] === 100 && reloaded.fs[0] === WHAMMY_ACTION,
    "momentary Whammy: save and recall keep the assignment and interval, and clear the hold");
  await act("/api/down/fs_dn"); await act("/api/down/fs_up");
  const tuner = await state();
  await act("/api/up/fs_dn"); await act("/api/up/fs_up");
  ok(tuner.mode === "tuner" && tuner.whammyUnison, "momentary Whammy: the two-switch tuner shortcut cancels a hold");
}
ed.close();

// ---- 8. the update simulator: the installer's identify over the shim ----
execFileSync("python3", [join(ROOT, "tests", "fixtures.py"), TMP], { stdio: "ignore" });
await sim.close();
sim = await startSim({ port: 0, update: join(TMP, "flash_old.bin") });
info = await get("/api/info");
ok(info.kind === "update" && info.port === "YAFX" && info.log.some((l) => /PocketX_923/.test(l)), "--update: devsim runs the update code on the flash image (OpenPocket 923)");
ok((await fetch(sim.url + "/api/state")).status === 409, "--update: no screen or controls");
shim = await openShim(sim.url);
access = await shim.navigator.requestMIDIAccess({ sysex: true });
const up = new Updater(access, () => { });
const dev = await up.identify();
ok(dev && dev.id && dev.id.text === "PocketX_923", `installer (pxota.js) over the shim: found ${dev && dev.id && dev.id.text}`);
await sim.close();

rmSync(TMP, { recursive: true, force: true });
console.log(failed ? `\n${failed} FAILED` : "\nsimulator: ok");
process.exit(failed ? 1 : 0);
