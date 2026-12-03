// SPDX-License-Identifier: GPL-3.0-only
// research/io-latency: node tools/research/iolat/ua.mjs [on|off]   read or set the USB AUDIO setting; prints the stats
import { Editor } from "../../../docs/pxedit.js";
import { nodeMidiAccess } from "../../midi-node.mjs";
const midi = (await import("@julusian/midi")).default;
const ed = new Editor(nodeMidiAccess(midi)); await ed.connect();
const a = process.argv[2];
console.log(JSON.stringify(a === "on" || a === "off" ? await ed.usbAudio(a === "on") : await ed.usbAudio()));
ed.close(); process.exit(0);
