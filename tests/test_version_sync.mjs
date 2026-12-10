// Every place that carries the firmware version must agree with firmware/openpocket.c (OP_VERSION_NUM, major.minor.patch).
// The checklist is in CLAUDE.md ("Version bump"). Run: node tests/test_version_sync.mjs
import { readFileSync, existsSync } from "node:fs";
import { fileURLToPath } from "node:url";
const R = (p) => readFileSync(fileURLToPath(new URL("../" + p, import.meta.url)), "utf8");
let failed = 0;
const ok = (c, what) => { console.log(`${what.padEnd(78)} ${c ? "ok" : "FAIL"}`); if (!c) failed++; };

const fw = R("firmware/openpocket.c");
const v = /#define OP_VERSION_NUM "(\d+\.\d+\.\d+)"/.exec(fw)?.[1];
ok(!!v, "openpocket.c: OP_VERSION_NUM is major.minor.patch");
if (!v) process.exit(1);
console.log(`firmware version ${v}`);
ok(!/#define OP_BUILD_NUM/.test(fw), "openpocket.c: no separate OP_BUILD_NUM (the identity is the version)");
const cl = R("docs/CHANGELOG.md");
ok(/^## .*$/m.exec(cl)[0] === `## YAFX ${v}`, `CHANGELOG.md: newest entry is YAFX ${v}`);
const inst = R("docs/install.html");
ok(inst.includes(`data-version="${v}"`) && inst.includes(`What’s new in ${v}`), `install.html: the "what's new" card is ${v}`);
ok(inst.includes(`cmpVersion(m.version, "${v}") < 0) $("whatsnew")`), `install.html: the card's manifest gate is ${v}`);
ok(R("docs/firmware/README.md").includes(`PocketX_${v}.fwsc`), `docs/firmware/README.md names PocketX_${v}`);
for (const f of ["docs/compare.html", "docs/sounds.html", "docs/DIFFERENCES-FROM-UPSTREAM.md"]) {
  const t = R(f), old = [...t.matchAll(/YAFX v(1\d\d)\b|v(1\d\d) \/ build|\b(\d+\.\d+\.\d+)\b/g)].map((m) => m[1] || m[2] || m[3]).filter((x) => x !== v);
  ok(t.includes(v) && !old.length, `${f}: baseline label is ${v}${old.length ? " (found " + [...new Set(old)] + ")" : ""}`);
}
const pg = R("tests/browser/test_page.mjs");
ok(pg.includes(`_${v}`) && pg.includes(`version: "${v}"`), `tests/browser/test_page.mjs: manifest fixture is ${v}`);
if (existsSync(new URL("../docs/firmware/manifest.json", import.meta.url))) {
  const m = JSON.parse(R("docs/firmware/manifest.json"));
  ok(m.version === v && m.packages.every((p) => p.product.endsWith("_" + v)), `docs/firmware/manifest.json (built) is ${v}`);
}
console.log(failed ? `\n${failed} FAILED` : "\nversion numbers agree everywhere");
process.exit(failed ? 1 : 0);
