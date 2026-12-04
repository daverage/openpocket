#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-only
// The one host-side entry point of the OpenPocket build (macOS, Linux, Windows; Node 18+). The Makefile and the
// .bat files only call this. Every Docker command line lives here.
//   node tools/op.mjs doctor | build | ble | test | package | clean | shell | image | serve [editor|build|ble]
//   node tools/op.mjs flash --dry-run | --confirm-flash [--rescue] [--package FILE]   (writes to a connected pedal: docs/BUILDING.md)
//   node tools/op.mjs log [--follow] [--json] [--wait SEC] [--scan SEC]   (reads a connected pedal's state: docs/BLE-TEST.md)
//   node tools/op.mjs dsp [--presets A,B] [--seconds SEC] [--json]   (the DSP's load, late blocks and bypass per preset, over USB)
//   node tools/op.mjs render in.wav [out.wav] [preset]   |   node tools/op.mjs appimage [fm1-1.bin]
//   node tools/op.mjs rescue [--write] [options]   (restore a looping BlackBox from its UBOOT state; read-only without --write; docs/RESCUE.md)
//   node tools/op.mjs rescue-check   (the UBOOT rescue tool against a simulated pedal: Python 3 only, no Docker)
//   node tools/op.mjs sim [--port 8766] [--flash FILE] [--reset] | --update FLASH.bin   the hosted simulated pedal
//   node tools/op.mjs wasm   the engine as WebAssembly for the simulated pedal's sound (tools/sim/px_engine.wasm)
// NATIVE=1 runs the commands on this machine (toolchain from firmware/setup.sh) instead of in the container.
import { spawnSync } from "node:child_process";
import { existsSync, readdirSync, rmSync } from "node:fs";
import { dirname, isAbsolute, relative, resolve, sep } from "node:path";
import { fileURLToPath } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const IMAGE = "openpocket-build";
const native = Boolean(process.env.NATIVE || process.env.OP_IN_CONTAINER);
const python = process.platform === "win32" ? ["py", "-3"] : ["python3"];
const OUTS = "firmware/openpocket.bin docs/firmware/*.fwsc docs/firmware/manifest.json";
const SYNTH2 = "firmware/openpocket-synth2.bin docs/firmware/synth2/*.fwsc docs/firmware/synth2/manifest.json";
const TEST = "firmware/openpocket-midi-test.bin docs/firmware/midi-test/*.fwsc docs/firmware/midi-test/manifest.json";

function fail(message) {
  console.error(`\nERROR: ${message}`);
  process.exit(1);
}

function exec(cmd, args, opts = {}) {
  const r = spawnSync(cmd, args, { stdio: "inherit", cwd: root, ...opts });
  if (r.error) fail(`could not run ${cmd}: ${r.error.message}`);
  return r.status ?? 1;
}

function needDocker() {
  const r = spawnSync("docker", ["info"], { stdio: "ignore" });
  if (r.error || r.status !== 0) {
    fail("Docker is not installed or not running. Install and start Docker Desktop (or Docker on Linux, or `colima start`). See docs/BUILDING.md.");
  }
}

function image() {
  needDocker();
  return exec("docker", ["build", "--platform", "linux/amd64", "-t", IMAGE, "."]);
}

function inContainer(args, { tty = false } = {}) {
  if (native) return exec(args[0], args.slice(1));
  const built = image();
  if (built !== 0) return built;
  const user = process.getuid ? ["--user", `${process.getuid()}:${process.getgid()}`] : [];
  return exec("docker", [
    "run", "--rm", ...(tty ? ["-it"] : []), "--platform", "linux/amd64", ...user,
    "-e", "HOME=/tmp", "-v", `${root}:/src`, "-w", "/src", IMAGE, ...args,
  ]);
}

function inside(path) {
  const rel = relative(root, resolve(process.cwd(), path));
  if (rel === "" || rel.startsWith("..") || isAbsolute(rel)) fail(`${path} must be inside the OpenPocket folder (${root}).`);
  return rel.split(sep).join("/");
}

const commands = {
  doctor() {                                   // prerequisites, one line each; exit 1 when the build cannot work
    let bad = 0;
    const line = (ok, text) => { console.log(`${ok ? "ok  " : "FAIL"} ${text}`); if (!ok) bad = 1; };
    line(Number(process.versions.node.split(".")[0]) >= 18, `Node ${process.versions.node} (18 or newer)`);
    const info = spawnSync("docker", ["info"], { stdio: "ignore" });
    const up = !info.error && info.status === 0;
    line(up, up ? "Docker is running" : "Docker is not installed or not running (Docker Desktop, Docker, or `colima start`)");
    if (up) {
      const img = spawnSync("docker", ["image", "inspect", IMAGE], { stdio: "ignore" });
      console.log(img.status === 0 ? `ok   image ${IMAGE} is built` : `note image ${IMAGE} is not built yet: the first build or \`image\` makes it (about 1 minute)`);
    }
    const rescue = spawnSync(python[0], [...python.slice(1), "tools/uboot_rescue.py", "--check"], { cwd: root, encoding: "utf8" });
    if (rescue.error) console.log("note rescue (looping pedal): Python 3 not found, `make rescue` is unavailable");
    else for (const l of rescue.stdout.split("\n").filter(Boolean)) console.log(l.startsWith("FAIL") ? `note rescue: ${l.slice(5)}` : `${l.slice(0, 4)} rescue: ${l.slice(5)}`);
    const cc = spawnSync(process.env.CC || "cc", ["--version"], { stdio: "ignore" });
    console.log(cc.error || cc.status !== 0 ? "note no C compiler (cc): `sim`, the hosted simulated pedal, needs one (Xcode command line tools, build-essential)" : "ok   C compiler for `sim`");
    if (process.arch === "arm64") console.log("note ARM machine: the linux/amd64 toolchain runs under emulation (a `test` takes about 1 minute)");
    return bad;
  },
  image,
  build: () => inContainer(["sh", "firmware/build.sh"]),
  ble: () => inContainer(["sh", "-c", "OP_BLE=1 sh firmware/build.sh && sha256sum firmware/openpocket-ble.bin build/ble/*.fwsc"]),   // the Bluetooth MIDI test image (docs/BLE-TEST.md)
  test: () => inContainer(["sh", "tests/run_tests.sh"]),
  package: () => inContainer(["sh", "-c", `sh firmware/build.sh && mkdir -p build && sha256sum ${OUTS} > build/SHA256SUMS && cat build/SHA256SUMS`]),
  // Synth2 test channel: version 1 -> PocketX_901 (s1), 2 -> PocketX_902 (s2, fix pass 1), 3 -> 903 (RANGE restored), 4 -> 904 (RANGE on LOWEST, gain x0.7), 5 -> 905 (RANGE make-up on LOWEST), 6 -> 906 (ARCADE dry routing, ARCADE SPLIT), 7 -> 907 (ENSEMBLE stage A), 8 -> 908 (fix pass 2: hard-mute re-trigger, ENSEMBLE beating), 9 -> 909 (fix pass 3: pitch held while the level collapses), 10 -> 910 (fix pass 3b: bleeps, fast release on a hard mute), 11 -> 911 (fix pass 4: ANALOG detuned patches, second oscillator MIX 16), 12 -> 912 (stage B: WHEEL organ in ENSEMBLE slots 5-9), 13 -> 913 (fix pass 5: dead picks, same-sample kills, harmonic-start confirmation), 14 -> 914 (stage F: INSTRUMENT rename, ENSEMBLE multi-voice stacks), 15 -> 915 (Felucca's own envelope curves), 16 -> 916 (stage G: CHOIR, the VOICE formant engine), 17 -> 917 (fix pass 6: pick-strength dynamics, slurs, 12 ms pitch glide), 18 -> 918 (fast runs: the slur rule only for picks clearly softer than the ringing note, 6 ms glide), 19 -> 919 (FOLLOW patches: leads, bass and organs do not restart per pick), 20 -> 920 (SFX APPLAUSE), 21 -> 921 (APPLAUSE follows the guitar: trigger, clap voices; the first 12 factory presets show the synths), 22 -> 922 (APPLAUSE MIX 100 = no guitar) / BlackBox_90N in docs/firmware/synth2/ (docs/research/synth2/SYNTH2-PLAN.md); never the installer default
  "package-synth2": () => inContainer(["sh", "-c", `OP_CHANNEL=synth2 OP_TEST_VERSION=${process.env.OP_TEST_VERSION || 22} sh firmware/build.sh && mkdir -p build && sha256sum ${SYNTH2} > build/SHA256SUMS-synth2 && cat build/SHA256SUMS-synth2`]),
  // waveform-following synths test (BANK ORGAN, engine/px_banksyn.h): 90 -> 990 (organ), 91 -> 991 (+6 dB), 92 -> 992 (all the bank / lead / square synths, the tracker synths and CROSS OSC retired), 93 -> 993 (12-STRING, BELL PAD, bank leads retired), 94 -> 994 (POLY SHIFTER on the bank, SQUARE SYNTH HQ retired, softer flute breath), 95 -> 995 (DROP TUNE) in docs/firmware/organ-bank/
  "package-organ-bank": () => inContainer(["sh", "-c", "OP_CHANNEL=organ-bank OP_TEST_VERSION=95 sh firmware/build.sh"]),
  "package-synth-tracking": () => inContainer(["sh", "-c",
    "OP_CHANNEL=synth-tracking OP_TEST_VERSION=84 OP_DSP_EXTRA=-DPX_SYNTH_TRACKING_TEST sh firmware/build.sh"]),
  "package-fuzzface-perf": () => inContainer(["sh", "-c",
    "OP_CHANNEL=fuzzface-perf OP_TEST_VERSION=88 OP_DSP_EXTRA=-DPXP_FF_TABLE_EXP sh firmware/build.sh"]),
  "package-rangemaster-perf": () => inContainer(["sh", "-c",
    "OP_CHANNEL=rangemaster-perf OP_TEST_VERSION=89 OP_DSP_EXTRA='-DPXP_FF_TABLE_EXP -DPXP_RM_TABLE_EXP' sh firmware/build.sh"]),
  "package-clock-probe": () => inContainer(["sh", "-c",
    "OP_CHANNEL=clock-probe OP_TEST_VERSION=106 OP_DSP_EXTRA=-DOP_CLOCK_PROBE sh firmware/build.sh"]),
  "package-io64": () => inContainer(["sh", "-c",
    "OP_CHANNEL=io64 OP_TEST_VERSION=106 OP_DSP_EXTRA=-DOP_IO64=1 sh firmware/build.sh"]),
  "package-c1diag-360": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1diag360 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_CPU_MULT=270u' sh firmware/build.sh"]),
  "package-regdump": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdump OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=270u' sh firmware/build.sh"]),
  "package-regdump-360": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdump360 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=270u' sh firmware/build.sh"]),
  "package-regdump-372": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdump372 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u' sh firmware/build.sh"]),
  "package-regdump-384": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdump384 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=288u' sh firmware/build.sh"]),
  "package-regdump-v384": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdumpv384 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_VRAISE=1 -DOP_CPU_MULT=288u' sh firmware/build.sh"]),
  "package-regdump-v396": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdumpv396 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_VRAISE=1 -DOP_CPU_MULT=297u' sh firmware/build.sh"]),
  "package-regdump-ldo360": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdumpldo360 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_VRAISE=1 -DOP_CPU_MULT=270u' sh firmware/build.sh"]),
  "package-regdump-dcdc360": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdumpdcdc360 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_VRAISE=1 -DOP_DCDC=1 -DOP_CPU_MULT=270u' sh firmware/build.sh"]),
  "package-regdump-q372": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdumpq372 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u' sh firmware/build.sh"]),
  "package-regdump-qv384": () => inContainer(["sh", "-c",
    "OP_CHANNEL=regdumpqv384 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_VRAISE=1 -DOP_CPU_MULT=288u' sh firmware/build.sh"]),
  "package-rstclr": () => inContainer(["sh", "-c",
    "OP_CHANNEL=rstclr OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_RSTCLR=1' sh firmware/build.sh"]),
  "package-rsttest": () => inContainer(["sh", "-c",
    "OP_CHANNEL=rsttest OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_RSTCLR=1 -DOP_RSTTEST=1' sh firmware/build.sh"]),
  "package-wdtexc": () => inContainer(["sh", "-c",
    "OP_CHANNEL=wdtexc OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_WDTEXC=1' sh firmware/build.sh"]),
  "package-wdttest": () => inContainer(["sh", "-c",
    "OP_CHANNEL=wdttest OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_WDTEXC=1 -DOP_WDTTEST=1' sh firmware/build.sh"]),
  "package-c1base": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1base OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=0' sh firmware/build.sh"]),
  "package-c1lock": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1lock OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=2' sh firmware/build.sh"]),
  "package-c1backoff": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1backoff OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=1' sh firmware/build.sh"]),
  "package-c1event": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1event OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=4' sh firmware/build.sh"]),
  "package-c1nojob": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1nojob OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=0 -DOP_C1NOJOB=1' sh firmware/build.sh"]),
  "package-hwbench": () => inContainer(["sh", "-c",
    "OP_CHANNEL=hwbench OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1NOJOB=1 -DOP_HWBENCH=1' sh firmware/build.sh"]),
  "package-irqstat": () => inContainer(["sh", "-c",
    "OP_CHANNEL=irqstat OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_IRQSTAT=1' sh firmware/build.sh"]),
  "package-dcdc": () => inContainer(["sh", "-c",
    "OP_CHANNEL=dcdc OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=0 -DOP_C1NOJOB=1 -DOP_DCDC_ONLY=1' sh firmware/build.sh"]),
  "package-dcdc-c1base": () => inContainer(["sh", "-c",
    "OP_CHANNEL=dcdcc1base OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=0 -DOP_DCDC_ONLY=1' sh firmware/build.sh"]),
  "package-c1base360": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1base360 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=270u -DOP_C1STAT=1 -DOP_C1SYNC=0' sh firmware/build.sh"]),
  "package-c1both": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1both OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_C1STAT=1 -DOP_C1SYNC=3' sh firmware/build.sh"]),
  "package-opt-o3": () => inContainer(["sh", "-c",
    "OP_CHANNEL=opto3 OP_TEST_VERSION=106 OP_DSP_OPT=-O3 OP_FW_OPT=-Os OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u' sh firmware/build.sh"]),
  "package-opt-o2": () => inContainer(["sh", "-c",
    "OP_CHANNEL=opto2 OP_TEST_VERSION=106 OP_DSP_OPT=-O2 OP_FW_OPT=-Os OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u' sh firmware/build.sh"]),
  "package-opt-os": () => inContainer(["sh", "-c",
    "OP_CHANNEL=optos OP_TEST_VERSION=106 OP_DSP_OPT=-Os OP_FW_OPT=-Os OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u' sh firmware/build.sh"]),
  "package-opt-fwo2": () => inContainer(["sh", "-c",
    "OP_CHANNEL=optfwo2 OP_TEST_VERSION=106 OP_DSP_OPT=-O2 OP_FW_OPT=-O2 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u' sh firmware/build.sh"]),
  "package-wdtv2": () => inContainer(["sh", "-c",
    "OP_CHANNEL=wdtv2 OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_WDTEXC=1 -DOP_WDTV2=1 ' sh firmware/build.sh"]),
  "package-wdtv2-irqoff": () => inContainer(["sh", "-c",
    "OP_CHANNEL=wdtv2irqoff OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_WDTEXC=1 -DOP_WDTV2=1 -DOP_WDTTEST=1' sh firmware/build.sh"]),
  "package-wdtv2-irqon": () => inContainer(["sh", "-c",
    "OP_CHANNEL=wdtv2irqon OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_WDTEXC=1 -DOP_WDTV2=1 -DOP_WDTTEST=3' sh firmware/build.sh"]),
  "package-wdtv2-fault": () => inContainer(["sh", "-c",
    "OP_CHANNEL=wdtv2fault OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_WDTEXC=1 -DOP_WDTV2=1 -DOP_WDTTEST=4' sh firmware/build.sh"]),
  "package-wdtback": () => inContainer(["sh", "-c",
    "OP_CHANNEL=wdtback OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=279u -DOP_WDTEXC=1 -DOP_WDTTEST=2' sh firmware/build.sh"]),
  "package-c1diag": () => inContainer(["sh", "-c",
    "OP_CHANNEL=c1diag OP_TEST_VERSION=106 OP_DSP_EXTRA=-DOP_C1DIAG=1 sh firmware/build.sh"]),
  "package-hwmath-diag": () => inContainer(["sh", "-c",
    "OP_CHANNEL=hwmath-diag OP_TEST_VERSION=107 OP_DSP_EXTRA=-DOP_HWMATH_DIAG sh firmware/build.sh"]),
  "package-test": () => inContainer(["sh", "-c", `OP_CHANNEL=midi-test sh firmware/build.sh && mkdir -p build && sha256sum ${TEST} > build/SHA256SUMS-midi-test && cat build/SHA256SUMS-midi-test`]),
  clean() {
    for (const p of ["build", "firmware/build", "firmware/build-ble", "firmware/openpocket.bin", "firmware/openpocket-ble.bin", "firmware/openpocket-midi-test.bin", "docs/firmware/midi-test", "firmware/openpocket-synth2.bin", "docs/firmware/synth2", "docs/firmware/manifest.json", "engine/px_render"]) {
      rmSync(resolve(root, p), { recursive: true, force: true });
    }
    const dir = resolve(root, "docs/firmware");
    for (const f of existsSync(dir) ? readdirSync(dir) : []) if (f.endsWith(".fwsc")) rmSync(resolve(dir, f));
    return 0;
  },
  shell: () => inContainer(["bash"], { tty: true }),
  async flash(args) {                          // runs on this machine: the pedal is a USB device, not in the container
    return (await import("./flash.mjs")).main(args);
  },
  async log(args) {                            // the same: reads the connected pedal, writes nothing
    return (await import("./log.mjs")).main(args);
  },
  async dsp(args) {                            // the same: the DSP's load, late blocks and bypass per preset (selects, saves nothing)
    return (await import("./dsp.mjs")).main(args);
  },
  serve([arg]) {
    const ble = arg === "ble";                 // the Bluetooth test packages (build/ble) instead of docs/firmware
    if (ble ? !existsSync(resolve(root, "build/ble/manifest.json")) : arg === "build" || !existsSync(resolve(root, "docs/firmware/manifest.json"))) {
      const built = ble ? commands.ble() : commands.build();
      if (built !== 0) return built;
    }
    const py = python;
    const r = spawnSync(py[0], [...py.slice(1), "tools/serve.py", arg === "editor" ? "editor.html" : "index.html", ...(ble ? ["build/ble"] : [])], { stdio: "inherit", cwd: root });
    if (r.error) fail("Python 3 is needed to serve the installer offline (python.org).");
    return r.status ?? 0;
  },
  rescue(args) {                               // read-only unless --write; macOS needs root to take the pedal from its own driver
    if (process.platform === "win32") fail("the rescue runs on macOS or Linux (it needs libusb and root). See docs/RESCUE.md.");
    const root_ = typeof process.getuid === "function" && process.getuid() === 0;
    const cmd = root_ || args.includes("--check") ? python : ["sudo", ...python];
    if (cmd[0] === "sudo") console.log(`rescue: ${args.includes("--write") ? "WRITE" : "read-only"} run; sudo asks for your password, then the tool waits for the pedal in its UBOOT state`);
    return exec(cmd[0], [...cmd.slice(1), "tools/uboot_rescue.py", ...args]);
  },
  "rescue-check"() {
    const r = spawnSync(python[0], [...python.slice(1), "tests/test_uboot_rescue.py"], { stdio: "inherit", cwd: root });
    if (r.error) fail("Python 3 is needed for the rescue tool tests (python.org).");
    return r.status ?? 1;
  },
  sim: (args) => exec(process.execPath, ["tools/sim.mjs", ...args]),   // the host's own Node and C compiler: no container
  wasm: () => inContainer(["sh", "engine/wasm.sh"]),
  render([input, output, preset]) {
    if (!input) fail("usage: render in.wav [out.wav] [preset 1..52]");
    const rel = inside(input);
    if (!existsSync(resolve(root, rel))) fail(`${input} not found.`);
    const out = output ? inside(output) : rel.replace(/\.[^./]*$/, "") + "_OpenPocket.wav";
    return inContainer(["bash", "engine/render.sh", rel, out, preset || "1"]);
  },
  appimage([dump]) {
    const rel = inside(dump || "fm1-1.bin");
    if (!existsSync(resolve(root, rel))) fail(`${rel} not found. Put your factory backup (the fm1-1.bin dump) there, or pass its path.`);
    if (!existsSync(resolve(root, "firmware/openpocket.bin"))) fail("firmware/openpocket.bin not found. Build first: node tools/op.mjs build (make build, build.bat).");
    return inContainer(["python3", "tools/pocketx_appimage.py", rel, "firmware/openpocket.bin", "fm1-300.bin"]);
  },
};

const [name, ...rest] = process.argv.slice(2);
if (!Object.hasOwn(commands, name)) fail(`usage: node tools/op.mjs ${Object.keys(commands).join(" | ")}`);
process.exit(await commands[name](rest));
