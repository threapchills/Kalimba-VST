// Fails if the C++ and JavaScript engines disagree on any scenario.
const fs = require("fs");
let bad = false;
for (let s = 0; s < 4; s++) {
  const a = new Float32Array(new Uint8Array(fs.readFileSync(`cpp${s}.raw`)).buffer), b = new Float32Array(new Uint8Array(fs.readFileSync(`js${s}.raw`)).buffer);
  let d = a.length === b.length ? 0 : 9, peak = 0;
  for (let i = 0; i < Math.min(a.length, b.length); i++) { d = Math.max(d, Math.abs(a[i] - b[i])); peak = Math.max(peak, Math.abs(b[i])); }
  console.log(`scenario ${s}: ${a.length} samples, peak ${peak.toFixed(3)}, max difference ${d.toExponential(2)}`);
  if (d > 1e-4) bad = true;
}
process.exit(bad ? 1 : 0);
