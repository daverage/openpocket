// Waits for the pedal's MIDI port ("OpenPocket") to vanish and come back (a physical power cycle). Exit 0 seen, 1 timeout waiting, 3 vanished but never returned.
//   node tools/research/wp4/portwatch.mjs [WAIT_SECONDS_FOR_VANISH]
const midi = (await import("@julusian/midi")).default;
const present = () => { const i = new midi.Input(); try { const n = i.getPortCount(); for (let k = 0; k < n; k++) if (/OpenPocket/i.test(i.getPortName(k))) return true; return false; } finally { try { i.closePort(); } catch (_) { } } };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const W = Number(process.argv[2] || 900) * 1000, t0 = Date.now(), ts = () => new Date().toISOString();
console.log(`${ts()} watching; pedal present: ${present()}`);
let gone = null;
while (Date.now() - t0 < W) { if (!present()) { gone = Date.now(); console.log(`${ts()} port gone`); break; } await sleep(100); }
if (!gone) { console.log(`${ts()} timeout: no power cycle seen`); process.exit(1); }
while (Date.now() - gone < 120000) { if (present()) { console.log(`${ts()} port back after ${((Date.now() - gone) / 1000).toFixed(1)} s`); process.exit(0); } await sleep(100); }
console.log(`${ts()} port did not return within 120 s`); process.exit(3);
