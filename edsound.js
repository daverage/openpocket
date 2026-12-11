// SPDX-License-Identifier: GPL-3.0-only
// OpenPocket web editor: the current sound. Its name and what can be done with it, the signal chain (the order, what is
// on), and the block editor (type, settings). Every change plays at once on the pedal; a change made on the pedal shows here.

import { app, $, h, icon, on, emit, blk, typeOf, choices, act, menu, slotName, toast } from "./edcore.js";
import { costPct } from "./pxcost.js";
import { PATCH_ACTION, VALVE_ACTION, VALVE_LEVEL_UNITY, WHAMMY_ACTION } from "./pxedit.js";
import { save, saveAs, typedName, revert, exportOne, setCompare, comparing, duplicate, moveTo, restoreFactory } from "./edpresets.js";

let dragging = null;
// v75: the footswitches in STOMP mode (protocol 5): the pedal's own state, read after every change that reaches us (its state frames carry a hash of it)
let fs = null;
const FS_NONE = 15, FS_BYP = 12;
const valveOption = (label) => app.ed?.hasValve ? [[VALVE_ACTION, label]] : [];
// v75: the gestures (protocol 9): a double tap (in STOMP mode; v100: and SCENE mode) and a hold of each footswitch, each an action
const GEST = [["ldbl", "Left: double tap"], ["lhold", "Left: hold"], ["rdbl", "Right: double tap"], ["rhold", "Right: hold"]];
function gestOptions(sel, v) {
  sel.textContent = "";
  const opts = [[FS_NONE, "Nothing"], ...valveOption("Switch Valve on / off"), ...app.cat.blocks.map((B, i) => [i, `Switch ${B.label} on / off`]), [FS_BYP, "BYPASS on / off"], [16, "The tuner"], [17, "Next preset"], [18, "Previous preset"], [19, "STOMP / PATCH mode"]];
  for (const [value, text] of opts) sel.append(h("option", { value, text }));
  sel.value = opts.some(([x]) => x === v) ? v : FS_NONE;
}
const whammyOption = () => app.ed?.hasMomentaryWhammy ? [[WHAMMY_ACTION, "Whammy (momentary)"]] : [];
const fsValid = (v) => (v < app.cat.blocks.length || v === FS_BYP || (app.ed?.hasValve && v === VALVE_ACTION)
  || (app.ed?.hasMomentaryWhammy && v === WHAMMY_ACTION) ? v : FS_NONE);
async function refreshFs() {
  if (!app.ed || !app.ed.hasFootswitch) { fs = null; renderFs(); return; }
  try { fs = await app.ed.footswitch(); } catch (_) { return; }
  renderFs(); renderTiles();
}
function fsOptions(sel, v) {
  sel.textContent = "";
  for (const [value, text] of [...valveOption("Valve"), ...app.cat.blocks.map((B, i) => [i, `${B.label} · ${B.name}`]), [FS_BYP, "BYPASS (the dry guitar)"], ...whammyOption(), [FS_NONE, "Nothing"]]) sel.append(h("option", { value, text }));
  sel.value = v;
}
function renderFs() {
  const row = $("fsrow");
  row.hidden = !fs;
  if (!fs || !app.cat) return;
  const cmp = comparing(), scenes = app.st?.scenes?.mode;
  $("patchmode").setAttribute("aria-pressed", String(!scenes && !fs.stomp));
  $("stomp").setAttribute("aria-pressed", String(!scenes && fs.stomp));
  $("scenemode").hidden = !app.st?.scenes?.start;
  $("scenemode").setAttribute("aria-pressed", String(!!scenes));
  $("fsassignments").hidden = !fs.stomp && !scenes || (!!scenes && !fs.gestures);   // v100: SCENE mode shows the gestures only
  for (const id of ["fsl", "fsr"]) $(id).closest("label").hidden = !!scenes;
  $("fsmode").textContent = fs.bypass ? "Bypassed" : scenes ? "Scene" : fs.stomp ? "Stomp" : "Patch";
  if (document.activeElement !== $("fsl")) fsOptions($("fsl"), fsValid(fs.left));
  if (document.activeElement !== $("fsr")) fsOptions($("fsr"), fsValid(fs.right));
  document.querySelectorAll("#fsrow [data-gest]").forEach((el) => { el.hidden = !fs.gestures; });   // an older pedal has no gestures
  if (fs.gestures) GEST.forEach(([id], i) => {
    const s = $(id);
    if (document.activeElement !== s) gestOptions(s, fs.gestures[i]);
    s.disabled = fs.stomp && (i < 2 ? fs.left : fs.right) === WHAMMY_ACTION;
  });
  const st = $("fsstate");
  st.textContent = fs.bypass ? "BYPASSED: the dry guitar" : "";
  st.className = `fsstate${fs.bypass ? " byp" : ""}`;
  const help = $("fshelp");
  help.textContent = scenes ? (app.st.scenes.count === 2 ? "Either footswitch toggles between A and B." : "Left selects the previous scene. Right selects the next scene.") : fs.stomp ? (app.st?.scenes?.start ? "Footswitches use their stomp assignments. Pick scenes above." : "Footswitches use their stomp assignments.")
    : "The footswitches change the preset. The assignments are kept for Stomp mode.";
  if (fs.stomp && [fs.left, fs.right].includes(WHAMMY_ACTION))
    help.textContent = "Enable Whammy in PITCH. Hold its footswitch to glide to SHIFT, then release to return to unison.";
  row.inert = cmp;
}
function setFs(set) {
  if (comparing()) return;
  act(async () => { fs = await app.ed.footswitch(set); await sync(); renderFs(); renderTiles(); });
}

const formatDb = (db) => `${db > 0 ? "+" : ""}${db} dB`;
function paintRange(input) {
  const min = Number(input.min || 0), max = Number(input.max || 100);
  input.style.setProperty("--p", `${(Number(input.value) - min) * 100 / (max - min)}%`);
}
function renderPatch() {
  const p = app.st?.preset;
  $("patchrow").hidden = p?.patchVolume === undefined;
  if (p?.patchVolume === undefined) return;
  const el = $("patchvolume");
  if (document.activeElement !== el) el.value = p.patchVolume;
  paintRange(el);
  const text = formatDb(Math.round((p.patchVolume - 50) * 3) / 10);
  $("patchsummary").textContent = $("patchdb").textContent = text;
  el.setAttribute("aria-valuetext", text);
  el.disabled = comparing();
}
function renderValve() {
  renderPatch();
  const row = $("valverow"), p = app.st?.preset;
  row.hidden = !app.ed?.hasValve || !p;
  if (row.hidden) return;
  const sw = $("valveon"), input = $("valvedrive"), on = p.valveOn ? "On" : "Off";
  sw.setAttribute("aria-checked", String(!!p.valveOn));
  sw.querySelector("span").textContent = on;
  if (document.activeElement !== input) input.value = p.valveDrive;
  paintRange(input);
  const db = formatDb(Math.round(24 * (+input.value / 100) ** 2));
  $("valvedb").textContent = db;
  input.setAttribute("aria-valuetext", db);
  const level = $("valvelevel"), hasLevel = app.ed.hasValveLevel;
  $("valvelevelrow").hidden = !hasLevel;
  if (hasLevel && document.activeElement !== level) level.value = (p.valveLevel - VALVE_LEVEL_UNITY) / 2;
  if (hasLevel) paintRange(level);
  const levelDb = formatDb(+level.value);
  $("valveleveldb").textContent = levelDb;
  level.setAttribute("aria-valuetext", levelDb);
  $("valvesummary").textContent = hasLevel ? `${on} · Drive ${db} · Level ${levelDb}` : `${on} · ${db}`;
  $("valvecontrols").inert = comparing();
}
export function setValveOn(on) {
  if (!app.ed?.hasValve || comparing()) return;
  return act(async () => {
    await app.ed.setOn(VALVE_ACTION, on);
    await sync();
  });
}

// ---- live editing (also what a learned MIDI control calls) ----
const pendingParams = new Map();
let sendingParam = false;
export function sendParam(b, k, v) {
  if (!app.ed || comparing()) return;
  if (b === PATCH_ACTION) app.st.preset.patchVolume = v;
  else if (b === VALVE_ACTION) app.st.preset[k === 0 ? "valveDrive" : "valveLevel"] = v;
  else app.st.preset.p[b][k] = v;
  pendingParams.set(`${b}/${k}`, { b, k, v });
  if (!sendingParam) flushParam();
}
async function flushParam() {
  sendingParam = true;
  try {
    for (;;) {
      while (pendingParams.size) {
        const [key, q] = pendingParams.entries().next().value;
        pendingParams.delete(key);
        await app.ed.setParam(q.b, q.k, q.v);
      }
      await sync();
      if (!pendingParams.size) break;               // a value that came in meanwhile goes out too
    }
  } catch (_) { pendingParams.clear(); } finally { sendingParam = false; }
}
// the pedal's word on the sound after a change of ours (its "edited" flag): the other sections hear of it
async function sync() { app.st = await app.ed.state(); renderHeader(); emit("state", { own: true }); }

export function setFocus(b, tell = true) {
  app.focus = b; renderTiles(); renderPage();
  if (tell) act(() => app.ed.focus(b));
}
// v75: a block switched on, or another type chosen: will it fit? The pedal's load now, less what the block cost, plus what it will (docs/pxcost.js: an estimate)
function fitCheck(b, before, after) {
  const p = app.ping, B = blk(b);
  if (!p || p.bypass || !B) return;
  const cost = (s) => (s.on ? costPct(B.label, B.types[s.type] && B.types[s.type].name) : 0);
  const was = cost(before), will = cost(after), pred = Math.round(p.load - was + will);
  if (will > was && pred >= 85) toast(`${B.name} may not fit: the processor would reach about ${pred} % (the pedal's limit is 85 %). If it overloads, the pedal switches the heaviest block off.`, { kind: "info" });
}
export function setOn(b, v) {
  if (comparing()) return undefined;
  const type = app.st.preset.type[b], was = !!app.st.preset.on[b];
  return act(async () => { app.st.preset.on[b] = await app.ed.setOn(b, v); fitCheck(b, { on: was, type }, { on: app.st.preset.on[b], type }); await sync(); renderTiles(); renderPage(); });
}
export const toggle = (b) => setOn(b, !app.st.preset.on[b]);
export function setType(b, t) {
  if (comparing()) return undefined;
  const types = blk(b).types, n = types.length;
  const direction = t < app.st.preset.type[b] ? -1 : 1;
  t = ((t % n) + n) % n;
  while (!types[t].name) t = (t + direction + n) % n;
  const was = { on: !!app.st.preset.on[b], type: app.st.preset.type[b] };
  return act(async () => { app.st.preset.type[b] = await app.ed.setType(b, t); fitCheck(b, was, { on: was.on, type: app.st.preset.type[b] }); await sync(); renderTiles(); renderPage(); });
}
async function sendOrder(order) {
  await act(async () => { if (await app.ed.order(order) === 0) app.st.preset.order = order; await sync(); renderTiles(); renderPage(); });
}
function moveBlock(b, d) {
  if (comparing()) return;
  const o = [...app.st.preset.order], i = o.indexOf(b), j = i + d;
  if (j < 0 || j >= o.length) return;
  [o[i], o[j]] = [o[j], o[i]];
  sendOrder(o).then(() => document.querySelector(`.tile[data-b="${b}"] .tsel`)?.focus());
}

// ---- the header ----
function renderHeader() {
  const st = app.st, cmp = comparing();
  $("num").textContent = slotName(st.slot);
  if (document.activeElement !== $("name")) $("name").value = st.preset.name;
  $("name").disabled = cmp;
  const star = $("star");
  star.textContent = cmp ? "Hearing the saved preset" : st.dirty ? "Edited" : "";
  star.className = `state${cmp ? " cmp" : st.dirty ? " dirty" : ""}`;
  $("save").disabled = !st.dirty && !cmp;
  $("revert").disabled = !st.dirty && !cmp;
  $("compare").disabled = !st.dirty && !cmp;
  $("compare").setAttribute("aria-pressed", cmp ? "true" : "false");
  $("compare").textContent = cmp ? "Back to my changes" : "Compare";
  document.title = `${st.dirty ? "• " : ""}${slotName(st.slot)} ${st.preset.name} · YAFX Editor`;
  $("view-sound").classList.toggle("comparing", cmp);
  for (const id of ["tiles", "block"]) $(id).inert = cmp;
  $("hint").textContent = cmp ? "This is the preset as it is saved. Press “Back to my changes” to go on editing."
    : matchMedia("(pointer: coarse)").matches ? "Hold a block, then drag it to move it. The arrows in the panel below move it too."
    : "Drag a block to move it. Arrow keys choose a block, Space switches it, Alt + arrows move it.";
}

// ---- the chain ----
function renderTiles() {
  const box = $("tiles"), p = app.st.preset, had = box.contains(document.activeElement);
  box.textContent = "";
  p.order.forEach((b, i) => {
    const B = blk(b), is = !!p.on[b], sel = b === app.focus;
    const tsel = h("button", { type: "button", class: "tsel", tabIndex: sel ? 0 : -1, "aria-pressed": sel ? "true" : "false",
      "aria-label": `${B.name}, ${typeOf(p, b).name}, ${is ? "on" : "off"}, ${i + 1} of ${p.order.length}`, "aria-keyshortcuts": "Space Alt+ArrowLeft Alt+ArrowRight" },
      h("span", { class: "tl", text: B.label }), h("span", { class: "tt", text: typeOf(p, b).name }));
    const pw = h("button", { type: "button", class: "pw", tabIndex: -1, role: "switch", "aria-checked": is ? "true" : "false", "aria-label": `${B.name} ${is ? "on" : "off"}` },
      h("i"), h("span", { text: is ? "ON" : "OFF" }));
    const mark = fs ? (fs.left === b ? "L" : "") + (fs.right === b ? (fs.left === b ? "+R" : "R") : "") : "";   // the footswitches assigned to it (STOMP mode)
    const t = h("div", { class: `tile${is ? " on" : ""}${sel ? " sel" : ""}${dragging && dragging.b === b ? " drag" : ""}`, "data-b": b, style: `--c:${B.color}` }, tsel, pw, h("i", { class: "share" }),
      ...(mark ? [h("i", { class: "fsb", text: mark, title: `${mark === "L" ? "Left" : mark === "R" ? "Right" : "Both"} footswitch${fs.stomp ? "" : " (in STOMP mode)"}` })] : []));
    pw.onclick = () => toggle(b);
    tsel.onpointerdown = (e) => startDrag(e, t, b);
    tsel.onkeydown = (e) => {
      const d = e.key === "ArrowLeft" ? -1 : e.key === "ArrowRight" ? 1 : 0;
      if (d && e.altKey) { e.preventDefault(); moveBlock(b, d); }
      else if (d) { e.preventDefault(); const n = p.order[i + d]; if (n !== undefined) { setFocus(n); document.querySelector(`.tile[data-b="${n}"] .tsel`)?.focus(); } }
      else if (e.key === " ") { e.preventDefault(); toggle(b); }
      else if (e.key === "Enter") { e.preventDefault(); $("type").focus(); }
    };
    tsel.onclick = (e) => { if (e.detail === 0) setFocus(b); };      // (a pointer's click is the end of startDrag)
    box.append(t);
  });
  if (had) box.querySelector(".tile.sel .tsel")?.focus();
  renderShares();
}
function renderShares() {
  const prof = app.ping && app.ping.prof;
  for (const t of $("tiles").children) {
    const v = prof ? prof[+t.dataset.b] || 0 : 0;
    t.querySelector(".share").style.width = `${Math.min(100, v * 2)}%`;
    const off = !!(app.shed && app.shed.blocks.includes(+t.dataset.b));                  // v75: switched off by the pedal for the load
    t.classList.toggle("shed", off);
    t.title = off ? `${blk(+t.dataset.b).name}: switched off by the pedal for the load` : prof && v ? `${blk(+t.dataset.b).name}: ${v} % of the processor` : "";
  }
}
function startDrag(e, el, b) {
  if (e.button !== 0) return;
  const x0 = e.clientX, y0 = e.clientY, touch = e.pointerType === "touch";
  let ghost = null, order = null, armed = !touch;
  const lift = (ev) => {
    dragging = { b }; order = [...app.st.preset.order];
    ghost = el.cloneNode(true); ghost.classList.add("ghost"); ghost.style.width = `${el.getBoundingClientRect().width}px`;
    document.body.append(ghost); renderTiles(); place(ev);
  };
  const place = (ev) => { ghost.style.left = `${ev.clientX}px`; ghost.style.top = `${ev.clientY}px`; };
  // a finger holds still first, so that a swipe over the chain still scrolls the page
  const hold = touch ? setTimeout(() => { armed = true; lift(e); }, 280) : 0;
  const move = (ev) => {
    const far = Math.hypot(ev.clientX - x0, ev.clientY - y0) >= 6;
    if (!ghost) {
      if (!armed) { if (far) end(); return; }
      if (!far) return;
      lift(ev);
    }
    place(ev);
    // the tile under the pointer: the dragged block takes its place
    let best = -1, bd = 1e9;
    [...$("tiles").children].forEach((t, i) => { const r = t.getBoundingClientRect(); const d = Math.hypot(ev.clientX - (r.left + r.width / 2), ev.clientY - (r.top + r.height / 2)); if (d < bd) { bd = d; best = i; } });
    const cur = order.indexOf(b);
    if (best >= 0 && best !== cur) { order.splice(cur, 1); order.splice(best, 0, b); app.st.preset.order = [...order]; renderTiles(); }
  };
  const end = () => {
    clearTimeout(hold);
    removeEventListener("pointermove", move); removeEventListener("pointerup", up); removeEventListener("pointercancel", up);
  };
  const up = () => {
    end();
    if (ghost) { ghost.remove(); dragging = null; renderTiles(); sendOrder(order); }
    else { setFocus(b); document.querySelector(`.tile[data-b="${b}"] .tsel`)?.focus({ preventScroll: true }); }
  };
  addEventListener("pointermove", move); addEventListener("pointerup", up); addEventListener("pointercancel", up);
}

// ---- the block editor ----
// the options of a setting that is a choice
const paramChoices = (b, t, k, param) => choices(param);
const optionOf = (opts, v) => opts.find((o) => v >= o.lo && v <= o.hi) || opts[0];

function renderPage(fromPush) {
  const b = app.focus, B = blk(b), p = app.st.preset, T = typeOf(p, b), is = !!p.on[b];
  $("block").style.setProperty("--c", B.color);
  $("block").classList.toggle("off", !is);
  $("bname").textContent = B.name;
  const pos = p.order.indexOf(b);
  $("bpos").textContent = `${pos + 1} of ${p.order.length} in the chain`;
  const sw = $("onoff");
  sw.setAttribute("aria-checked", is ? "true" : "false");
  sw.setAttribute("aria-label", `${B.name} ${is ? "on" : "off"}`);
  sw.querySelector("span").textContent = is ? "On" : "Off";
  $("mvl").disabled = pos <= 0; $("mvr").disabled = pos >= p.order.length - 1;
  const sel = $("type");
  if (sel.dataset.b !== String(b) || sel.options.length !== B.types.filter((t) => t.name).length) {         // (v75: the pedal sends no retired type: it turns one into a live type, off)
    sel.textContent = "";
    B.types.forEach((t, i) => { if (t.name) sel.append(h("option", { value: i, text: t.name })); });
    sel.dataset.b = b;
  }
  sel.value = p.type[b];
  sel.setAttribute("aria-label", `${B.name} type`);
  const one = B.types.length < 2;
  sel.disabled = one; $("tprev").disabled = one; $("tnext").disabled = one;

  const box = $("params");
  const names = (T.params[0] && T.params[0].texts ? T.params[0].texts.join("|") : "");     // (the slots' names change)
  const sig = `${b}:${p.type[b]}:${names}`;
  if (box.dataset.sig !== sig) {
    box.textContent = "";
    T.params.forEach((param, k) => {
      const id = `p${k}`, opts = paramChoices(b, p.type[b], k, param);
      let ctl;
      if (opts && opts.length <= 4) {
        ctl = h("div", { class: "seg", id, role: "radiogroup", "aria-label": param.name }, opts.map((o) =>
          h("button", { type: "button", role: "radio", "data-v": o.value, text: o.label, onclick: () => { sendParam(b, k, o.value); showVal(k); } })));
      } else if (opts) {
        ctl = h("select", { id, class: "choice", onchange: () => { sendParam(b, k, +ctl.value); showVal(k); renderNote(); } });
        ctl.append(...opts.map((o) => h("option", { value: o.value, text: o.label })));
      } else {
        ctl = h("input", { type: "range", id, min: 0, max: 100, step: 1 });
        ctl.oninput = () => { showVal(k); sendParam(b, k, +ctl.value); };
        ctl.onpointerdown = () => { ctl.dataset.held = "1"; };
        ctl.onpointerup = ctl.onpointercancel = () => { delete ctl.dataset.held; };
      }
      const step = (d) => h("button", { type: "button", class: "nudge", tabIndex: -1, "aria-label": `${param.name} ${d < 0 ? "down" : "up"} one step`,
        onclick: () => { const v = Math.max(0, Math.min(100, +ctl.value + d)); ctl.value = v; showVal(k); sendParam(b, k, v); } }, icon(d < 0 ? "minus" : "plus"));
      const range = ctl.type === "range";
      box.append(h("div", { class: `prm${range ? "" : " one"}` },
        h("label", { for: range || ctl.tagName === "SELECT" ? id : null, text: param.name }),
        range && step(-1), ctl, range && step(1),
        range && h("output", { class: "val", for: id })));
    });
    if (!T.params.length) box.append(h("p", { class: "dim", text: "This type has no settings." }));
    box.dataset.sig = sig;
  }
  T.params.forEach((_, k) => {
    const c = $(`p${k}`), v = p.p[b][k];
    if (c.type === "range") { if (!(fromPush && (c.dataset.held || (document.activeElement === c && pendingParam)))) c.value = v; }
    else if (c.tagName === "SELECT") { const o = optionOf(paramChoices(b, p.type[b], k, T.params[k]), v); c.value = o.value; }
    showVal(k);
  });
  renderNote();
}
function showVal(k) {
  const c = $(`p${k}`), b = app.focus, p = app.st.preset, param = typeOf(p, b).params[k];
  if (!c || !param) return;
  if (c.type === "range") {
    const v = +c.value, t = param.texts && param.texts[v];
    const out = c.parentElement.querySelector(".val");
    out.textContent = t || String(v);
    c.style.setProperty("--p", `${v}%`);
    c.setAttribute("aria-valuetext", t || String(v));
  } else if (c.classList.contains("seg")) {
    const cur = optionOf(choices(param), p.p[b][k]);
    for (const r of c.children) { const is = +r.dataset.v === cur.value; r.setAttribute("aria-checked", is ? "true" : "false"); r.tabIndex = is ? 0 : -1; }
  }
}
// (v70: the note under a NAM amp's or a user IR's settings is gone; the box stays hidden)
function renderNote() { $("blocknote").hidden = true; }

export function initSound() {
  $("patchvolume").oninput = (e) => { sendParam(PATCH_ACTION, 0, +e.target.value); renderPatch(); };
  $("patchvolume").onblur = renderPatch;
  on("state", (o) => { if (!app.st) return; renderHeader(); renderValve(); if (!o.own) { renderTiles(); renderPage(o.push); } if (!o.own) refreshFs(); });
  on("compare", () => { renderHeader(); renderTiles(); renderPage(); renderFs(); renderValve(); });
  $("valveon").onclick = () => setValveOn(!app.st.preset.valveOn);
  $("valvedrive").oninput = (e) => { sendParam(VALVE_ACTION, 0, +e.target.value); renderValve(); };
  $("valvedrive").onblur = renderValve;
  $("valvelevel").oninput = (e) => { sendParam(VALVE_ACTION, 1, +e.target.value * 2 + VALVE_LEVEL_UNITY); renderValve(); };
  $("valvelevel").onblur = renderValve;
  $("patchmode").onclick = () => setFs({ stomp: false });
  $("stomp").onclick = () => setFs({ stomp: true });
  $("scenemode").onclick = () => {
    if (comparing()) return;
    act(async () => {
      if (await app.ed.scene(6, 1)) throw new Error("scene mode refused");
      await sync();
      await refreshFs();
    });
  };
  $("fsl").onchange = () => setFs({ left: +$("fsl").value });
  $("fsr").onchange = () => setFs({ right: +$("fsr").value });
  GEST.forEach(([id], i) => { $(id).onchange = () => setFs({ gestures: GEST.map((_, j) => (j === i ? +$(id).value : undefined)) }); });   // (v75: only the one that changed)
  on("ping", renderShares);
  $("onoff").onclick = () => toggle(app.focus);
  $("type").onchange = () => setType(app.focus, +$("type").value);
  $("tprev").onclick = () => setType(app.focus, app.st.preset.type[app.focus] - 1);
  $("tnext").onclick = () => setType(app.focus, app.st.preset.type[app.focus] + 1);
  $("mvl").onclick = () => moveBlock(app.focus, -1);
  $("mvr").onclick = () => moveBlock(app.focus, 1);
  $("name").onchange = () => act(async () => { app.st.preset.name = await app.ed.name($("name").value); $("name").value = app.st.preset.name; await sync(); });
  $("name").oninput = () => { if (!app.st.dirty) $("save").disabled = typedName() === null; };   // a new name being typed can be saved
  $("name").onkeydown = (e) => { if (e.key === "Enter") $("name").blur(); else if (e.key === "Escape") { $("name").value = app.st.preset.name; $("name").blur(); } };
  $("save").onclick = () => save();
  $("saveas").onclick = () => saveAs();
  $("revert").onclick = () => revert();
  $("compare").onclick = () => setCompare(!comparing());
  $("pmore").onclick = (e) => {
    const s = app.st.slot, narrow = matchMedia("(max-width: 899px)").matches, cmp = comparing();
    menu(e.currentTarget, [
      narrow && { label: cmp ? "Back to my changes" : "Compare with the saved preset", run: () => setCompare(!cmp), disabled: !app.st.dirty && !cmp, why: "Nothing was changed." },
      narrow && { label: "Revert", run: () => revert(), disabled: !app.st.dirty && !cmp, why: "Nothing was changed." },
      narrow && "-",
      { label: "Copy to…", run: () => duplicate(s) },
      { label: "Move to…", run: () => moveTo(s) },
      { label: "Export", run: () => exportOne(s) },
      "-",
      { label: "Back to factory", run: () => restoreFactory(s), danger: true, disabled: !app.slots[s].saved, why: "This is already the factory preset." },
    ]);
  };
  // a block lifted with a finger: the page stays still under it
  $("tiles").addEventListener("touchmove", (e) => { if (dragging) e.preventDefault(); }, { passive: false });
  // arrows on a segmented choice
  $("params").addEventListener("keydown", (e) => {
    const seg = e.target.closest(".seg");
    if (!seg || !["ArrowLeft", "ArrowRight", "ArrowUp", "ArrowDown"].includes(e.key)) return;
    e.preventDefault();
    const r = [...seg.children], i = r.indexOf(e.target), n = r[(i + (e.key === "ArrowLeft" || e.key === "ArrowUp" ? -1 : 1) + r.length) % r.length];
    n.click(); n.focus();
  });
}
