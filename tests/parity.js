// Renders the same scenario as parity.cpp with the JS engine.
require("../ui/engine.js"); const fs = require("fs");
const scenario = +(process.argv[2] || 0), out = process.argv[3] || "js.raw";
const e = createKalimbaEngine(48000), S = (k, v) => e.setParam(k, v);
const blocks = Math.floor(48000 * 3 / 128), L = new Float32Array(128), R = new Float32Array(128), chunks = [];
if (scenario === 1) { S("buzz", 0.6); S("follow", 1); S("body", 1); S("resonator", 1); S("exciter", 2); S("drive", 0.5); S("driveType", 1); S("revTone", -0.5); S("revMod", 0.8); }
if (scenario === 2) { S("resonator", 8); S("exciter", 4); S("air", 0.7); S("restless", 0.8); S("bend", 0.5); S("warp", 0.7); S("drive", 0.6); S("driveType", 2); S("driveWhere", 1); S("revDecay", 9); S("letRing", 0); S("drift", 12); }
if (scenario === 3) { for (let n = 0; n < 128; n++) e.setTine(n, (n * 37 % 100) / 100, (Math.imul(n, 2654435761) + 99) >>> 0); S("follow", 1); S("buzz", 0.3); }
for (let b = 0; b < blocks; b++) {
  if (b === 0) { e.noteOn(60, 0.8); e.noteOn(67, 0.5); }
  if (b === 60) e.noteOn(48, 1.0);
  if (b === 120) { e.noteOn(60, 0.9); e.noteOn(72, 0.7); e.noteOn(76, 0.6); e.noteOn(33, 0.9); }
  if (b === 200) { e.noteOff(60); e.noteOff(67); S("size", 1.3); S("revSize", 1.6); }
  if (b === 300) { S("pitchBend", 1.5); for (let n = 80; n < 100; n++) e.noteOn(n, 0.6); }
  if (b === 420) { S("pitchBend", 0); S("pullScale", 0.5); e.noteOn(55, 0.8); e.noteOn(62, 0.8); e.noteOff(48); }
  if (b === 600) { e.noteOn(57, 1.0); e.noteOn(64, 0.4); }
  e.process(L, R, 128);
  chunks.push(Buffer.from(new Uint8Array(L.buffer.slice(0))), Buffer.from(new Uint8Array(R.buffer.slice(0))));
}
fs.writeFileSync(out, Buffer.concat(chunks));
