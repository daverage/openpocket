// Every place that carries the firmware version must agree with firmware/openpocket.c (OP_VERSION_NUM).
// The checklist is in CLAUDE.md ("Version bump"). Run: node tests/test_version_sync.mjs
import { readFileSync, existsSync } from "node:fs";
import { fileURLToPath } from "node:url";
const R = (p) => readFileSync(fileURLToPath(new URL("../" + p, import.meta.url)), "utf8");
let failed = 0;
const ok = (c, what) => { console.log(`${what.padEnd(78)} ${c ? "ok" : "FAIL"}`); if (!c) failed++; };

const fw = R("firmware/openpocket.c");
const v = +/#define OP_VERSION_NUM "(\d+)"/.exec(fw)[1], b = 900 + v;
console.log(`firmware version v${v}, build ${b}`);
ok(new RegExp(`#define OP_BUILD_NUM "${b}"`).test(fw), `openpocket.c: OP_BUILD_NUM is "${b}" (900 + version)`);
const cl = R("docs/CHANGELOG.md");
ok(new RegExp(`^## (YAFX|OpenPocket) v${v} · build ${b}$`).test(/^## .*$/m.exec(cl)[0]), `CHANGELOG.md: newest entry is v${v} · build ${b}`);
const inst = R("docs/install.html");
ok(inst.includes(`id="build${b}"`) && inst.includes(`What’s new in build ${b}`), `install.html: the "what's new" card is build ${b}`);
ok(inst.includes(`m.version < ${v}) $("build${b}")`), `install.html: the card's manifest gate is ${v}`);
ok(R("docs/firmware/README.md").includes(`PocketX_${b}.fwsc`), `docs/firmware/README.md names PocketX_${b}`);
for (const f of ["docs/compare.html", "docs/sounds.html", "docs/DIFFERENCES-FROM-UPSTREAM.md"]) {
  const t = R(f), old = [...t.matchAll(/(?:YAFX|OpenPocket|at|—|vs) v(1\d\d)\b|v(1\d\d) \/ build/g)].map((m) => [, m[1] || m[2]]).map((m) => +m[1]).filter((n) => n !== v && n >= 100);
  ok(t.includes(`v${v}`) && !old.length, `${f}: baseline label is v${v}${old.length ? " (found v" + [...new Set(old)] + ")" : ""}`);
}
const pg = R("tests/browser/test_page.mjs");
ok(pg.includes(`_${b}`) && pg.includes(`version: ${v}`), `tests/browser/test_page.mjs: manifest fixture is v${v} / build ${b}`);
if (existsSync(new URL("../docs/firmware/manifest.json", import.meta.url))) {
  const m = JSON.parse(R("docs/firmware/manifest.json"));
  ok(m.version === v && m.packages.every((p) => p.product.endsWith("_" + b)), `docs/firmware/manifest.json (built) is v${v} · ${b}`);
}
console.log(failed ? `\n${failed} FAILED` : "\nversion numbers agree everywhere");
process.exit(failed ? 1 : 0);
