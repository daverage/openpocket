// SPDX-License-Identifier: GPL-3.0-only
// OpenPocket — the install page (docs/install.html) in a real browser (headless Chromium, Playwright), its Web MIDI
// bridged to the simulated pedal (tests/devsim.c): Connect, then Install, as a user would; screenshots in OUTDIR.
//   node tests/browser/test_page.mjs OUTDIR
import { spawn, execFileSync } from "node:child_process";
import { mkdtempSync, cpSync, readFileSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import { join, extname } from "node:path";
import { fileURLToPath } from "node:url";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const { chromium } = require("playwright");

const ROOT = fileURLToPath(new URL("../..", import.meta.url));
const OUT = process.argv[2] || mkdtempSync(join(tmpdir(), "oppage-"));
const SITE = mkdtempSync(join(tmpdir(), "opsite-"));
const FIX = mkdtempSync(join(tmpdir(), "opfix-"));
execFileSync("python3", [join(ROOT, "tests", "fixtures.py"), join(FIX, "firmware")], { stdio: "inherit" });
cpSync(join(ROOT, "docs"), SITE, { recursive: true });
cpSync(join(FIX, "firmware"), join(SITE, "firmware"), { recursive: true });
{ // the fixture packages keep the older numeric identities (PocketX_924); the installer's manifest needs an "X.Y.Z" version
  const mf = join(SITE, "firmware", "manifest.json");
  writeFileSync(mf, JSON.stringify({ ...JSON.parse(readFileSync(mf, "utf8")), version: "0.24.0" }, null, 2));
}

const TYPES = { ".html": "text/html", ".js": "text/javascript", ".json": "application/json", ".css": "text/css", ".md": "text/plain; charset=utf-8", ".svg": "image/svg+xml", ".png": "image/png", ".fwsc": "application/octet-stream" };
const server = createServer((req, res) => {
  try {
    const p = join(SITE, decodeURIComponent(req.url.split("?")[0]).replace(/\/$/, "/index.html"));
    const body = readFileSync(p);
    res.writeHead(200, { "content-type": TYPES[extname(p)] || "application/octet-stream" });
    res.end(body);
  } catch (_) { res.writeHead(404); res.end(); }
}).listen(0);
const url = `http://127.0.0.1:${server.address().port}/`;

let sim = null;
const simLog = [];
const browser = await chromium.launch();
const page = await browser.newPage({ viewport: { width: 820, height: 1100 }, colorScheme: "dark" });
await page.exposeFunction("simSend", (hex) => sim && sim.stdin.write(hex + "\n"));
page.on("console", (m) => { if (m.type() === "error") console.log("page error:", m.text()); });
page.on("pageerror", (e) => console.log("page exception:", e.message));
await page.addInitScript(() => {
  // a Web MIDI access over the simulated pedal; "#port NAME" renames (re-enumerates) its port pair
  const access = { inputs: new Map(), outputs: new Map(), onstatechange: null };
  let port = null;
  window.__simPort = (name) => {
    if (port) { port.input.state = "disconnected"; port.output.state = "disconnected"; }
    access.inputs.clear(); access.outputs.clear(); port = null;
    if (name !== "none") {
      const input = { name, state: "connected", onmidimessage: null, open: async () => {} };
      const output = { name, state: "connected", open: async () => {}, send: (b) => {
        if (output.state === "disconnected") throw new Error("disconnected");
        window.simSend([...b].map((x) => x.toString(16).padStart(2, "0")).join(""));
      } };
      port = { input, output };
      access.inputs.set(name, input); access.outputs.set(name, output);
    }
    if (access.onstatechange) access.onstatechange({});
  };
  window.__simIn = (hex) => {
    if (port && port.input.onmidimessage) port.input.onmidimessage({ data: Uint8Array.from(hex.match(/../g).map((h) => parseInt(h, 16))) });
  };
  navigator.requestMIDIAccess = async () => access;
});
let buf = "";
function startSim(...args) {
sim = spawn(join(ROOT, "build", "devsim"), [join(FIX, "firmware", "flash_old.bin"), ...args], { stdio: ["pipe", "pipe", "inherit"] });
sim.stdout.on("data", (d) => {
  buf += d.toString();
  let i;
  while ((i = buf.indexOf("\n")) >= 0) {
    const ln = buf.slice(0, i); buf = buf.slice(i + 1);
    if (ln.startsWith("#port ")) page.evaluate((n) => window.__simPort(n), ln.slice(6)).catch(() => {});
    else if (ln.startsWith("#log ")) simLog.push(ln.slice(5));
    else if (ln) page.evaluate((h) => window.__simIn(h), ln).catch(() => {});
  }
});
}

let failed = 0;
const ok = (c, what) => { console.log(`${what.padEnd(64)} ${c ? "ok" : "FAIL"}`); if (!c) failed++; };
{
  const latest = await browser.newPage({ viewport: { width: 390, height: 844 } });
  const packages = ["PocketX", "BlackBox"].map((model) => ({ model, product: `${model}_0.11.0`, file: `${model}_0.11.0.fwsc` }));
  await latest.route("**/firmware/manifest.json", (route) => route.fulfill({ json: { version: "0.11.0", packages } }));
  await latest.goto(url + "install.html");
  await latest.waitForFunction(() => document.getElementById("pkgver").textContent === "v0.11.0");
  ok(await latest.isVisible("#whatsnew"), "0.11.0 shows its notes");
  await latest.click("#pkgfiles summary");
  const downloads = await latest.locator("#pkgdownloads a").evaluateAll((links) => links.map((link) => link.getAttribute("href")));
  ok(downloads.join() === "firmware/PocketX_0.11.0.fwsc,firmware/BlackBox_0.11.0.fwsc", "downloads follow both model entries in the manifest");
  const notes = await latest.request.get(url + "CHANGELOG.md");
  ok(notes.ok() && (await notes.text()).includes("YAFX 0.11.0"), "the 0.11.0 release notes are available");
  ok(await latest.locator(".top .wordmark").isVisible(), "installer uses the shared YAFX navigation");
  ok(await latest.locator("body").evaluate(el => getComputedStyle(el).backgroundColor) === "rgb(22, 24, 25)", "installer uses the shared graphite palette");
  await latest.screenshot({ path: join(OUT, "page_0.11.0.png"), fullPage: true });
  await latest.goto(url);
  ok(await latest.getByRole("heading", {name:/Small pedal/}).isVisible(), "YAFX product homepage is accessible");
  ok(await latest.getByRole("link", {name:"Install YAFX"}).getAttribute("href")==="install.html", "homepage links to installer");
  await latest.goto(url + "compare.html");
  ok(await latest.getByRole("table").isVisible(), "formatted comparison table is accessible");
  await latest.goto(url + "guide.html?doc=CHANGELOG");
  await latest.waitForFunction(() => document.querySelector("#doc-content h1")?.textContent.includes("changelog"), null, {timeout:15000});
  ok(/1064 runs/.test(await latest.locator("#doc-content").textContent()), "formatted changelog loads from Markdown");
  await latest.goto(url + "guide.html?doc=SOUNDS-AND-CONTROLS#syn--waveform-following-synths");
  await latest.waitForSelector("#syn--waveform-following-synths", {timeout:15000});
  ok(await latest.locator("#doc-content table").count()>0, "effect guide has working GitHub-style anchors and rendered tables");
  await latest.goto(url + "sounds.html");
  await latest.fill("#effect-search","Sixpence");
  ok(await latest.locator(".effect:visible").count()===1, "effects catalogue filters by name");
  await latest.close();
}
await page.goto(url + "install.html");
await page.waitForTimeout(300);
startSim();
await page.waitForTimeout(300);
await page.screenshot({ path: join(OUT, "page_1_start.png"), fullPage: true });
await page.click("#connect");
await page.waitForSelector("#devinfo:not([hidden])", { timeout: 15000 });
const fw = await page.textContent("#d-fw");
ok(/Firmware v23/.test(fw), `detected: ${fw}`);
ok(await page.isEnabled("#install"), "Install enabled");
await page.screenshot({ path: join(OUT, "page_2_found.png"), fullPage: true });
await page.click("#install");
await page.waitForFunction(() => /PocketX_924/.test(document.getElementById("msg").textContent) ||
  document.getElementById("msg").classList.contains("err"), null, { timeout: 240000 });
const msg = await page.textContent("#msg");
ok(/PocketX_924/.test(msg), `result: ${msg}`);
ok(/Firmware v24/.test(msg) && await page.isVisible("#next") && /guide\.html\?doc=CHANGELOG$/.test(await page.getAttribute("#notes", "href")), "the result names the version and links the editor and the release notes");
ok(await page.$$eval("#steps span", (s) => s.length > 0 && s.every((e) => e.className === "done")), "every stage shows done, none still lit");
await page.waitForTimeout(1500);
ok(/Firmware v24/.test(await page.textContent("#d-fw")), "the page now sees Firmware v24");
await page.screenshot({ path: join(OUT, "page_3_done.png"), fullPage: true });
ok(simLog.some((l) => /step2 rc=0/.test(l)), "the simulated pedal wrote the new app");

// rescue mode: armed with no pedal; the install starts by itself when the pedal appears (issue #1)
sim.stdin.end(); sim = null; simLog.length = 0; buf = "";
await page.reload();
await page.waitForTimeout(300);
ok(!(await page.isVisible("#rescueOn")), "rescue mode sits in the advanced section, folded");
await page.click("details summary[data-t=rescue]");
await page.check("#rescueOn");
await page.waitForFunction(() => /rescue mode armed/.test(document.getElementById("log").textContent), null, { timeout: 15000 });
await page.click("#connect");
await page.waitForTimeout(300);
ok(!/PocketX_9/.test(await page.textContent("#msg")), "rescue: armed, nothing happens without a pedal");
startSim();
await page.waitForFunction(() => /PocketX_924/.test(document.getElementById("msg").textContent), null, { timeout: 240000 });
ok(/PocketX_924/.test(await page.textContent("#msg")), "rescue: the pedal appears, the install runs by itself");
ok(!(await page.isChecked("#rescueOn")), "rescue: the mode turns itself off once done");
await page.screenshot({ path: join(OUT, "page_4_rescue.png"), fullPage: true });

// V21 on its own is not proof that the factory bank is readable.
sim.stdin.end(); sim = null; simLog.length = 0; buf = "";
await page.reload();
startSim("--stock", "BlackBox_021");
await page.click("#connect");
await page.waitForSelector("#verify-factory:enabled", { timeout: 15000 });
ok(await page.isVisible("#v21-factory"), "BlackBox V21: the factory sound controls are visible");
await page.click("#verify-factory");
await page.waitForSelector("#msg.err", { timeout: 15000 });
ok(/sound bank/.test(await page.textContent("#msg")), "BlackBox V21: no bank reply means verification failed");
await page.click("#factory-uboot");
await page.waitForFunction(() => /USB recovery requested/.test(document.getElementById("msg").textContent));
ok(simLog.includes("uboot") && !simLog.some((l) => /step[12]/.test(l)), "BlackBox V21: recovery asks for UBOOT without running an OTA");

await browser.close();
if (sim) sim.stdin.end();
server.close();
console.log(failed ? `${failed} FAILED` : "page test passed", "| screenshots:", OUT);
process.exit(failed ? 1 : 0);
