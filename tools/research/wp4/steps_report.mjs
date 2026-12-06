// Per-step report of an e3dump --steps log: what each step did, how long it ran, and the deltas of the counters that matter.
//   node tools/research/wp4/steps_report.mjs LOG [LOG...]
import { readFileSync } from "node:fs";
for (const f of process.argv.slice(2)) {
  const ev = readFileSync(f, "utf8").trim().split("\n").map((l) => JSON.parse(l));
  const start = ev.find((e) => e.ev === "start"), rows = []; let cur = null, prev = start.rec ? { view: Object.fromEntries(Object.entries(start.rec.m).map(([k, m]) => [k, { n: m.n, over: m.over }])), late: start.rec.late, blocks: start.rec.blocks } : null;
  const snapView = (e) => ({ view: e.view, late: null, blocks: e.blocks });
  for (const e of ev) {
    if (e.ev === "step") { cur = { label: e.label, sets: JSON.stringify(e.sets), got: JSON.stringify(e.got), snaps: [], t: e.t }; rows.push(cur); }
    else if (e.ev === "snap" && cur && e.step === cur.label) cur.snaps.push(e);
    else if (e.ev === "error" || e.ev === "DEVICE LOST") { (cur || {}).err = ((cur || {}).err || "") + e.ev + " "; }
  }
  console.log(`\n# ${f}`);
  console.log("step".padEnd(34), "snaps", "blocks", "2core calls", "chk n/over", "chk_nv n", "fell max", "makeMax us", "late(x)", "peak", "2ndcore");
  let base = null;
  for (const r of rows) {
    const s = r.snaps; if (!s.length) { console.log(r.label.padEnd(34), "NO SNAPS", r.err || ""); continue; }
    const a = s[0], b = s[s.length - 1], v = (e, k, f) => e.view?.[k]?.[f] ?? 0;
    const d = (k, f) => v(b, k, f) - (base ? v(base, k, f) : 0);
    const mk = Math.max(...s.map((e) => v(e, "W_MAKE", "lastMaxUs"))), pk = Math.max(...s.map((e) => e.peak ?? 0));
    const fell = Math.max(...s.map((e) => v(e, "W_FELL", "maxUs")));
    // counters are since boot: report the deltas over this step (last snap minus the snap before the step)
    const nblocks = b.blocks - (base ? base.blocks : a.blocks);
    console.log(r.label.padEnd(34), String(s.length).padStart(5), String(nblocks).padStart(6), String(d("W_MAKE", "n")).padStart(11),
      `${d("W_CHK", "n")}/${d("W_CHK", "over")}`.padStart(10), String(d("W_CHK_NV", "n")).padStart(8), String(fell).padStart(8), String(mk).padStart(10),
      String(b.late - (base ? base.late : a.late)).padStart(7), String(pk).padStart(4), String(s.every((e) => e.secondCore)).padStart(7), r.err ? "ERR " + r.err : "");
    base = b;
  }
}
