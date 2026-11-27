/* Kalimba modal engine v4. Plain JS, no dependencies; written to port line for line to C++/JUCE.
   Chain: exciter -> resonator (up to 8 modes per voice) <-> body (8 modes; one shared box, or one per note) -> buzz -> drive -> reverb.
   "World" controls rewrite the physics: the overtone law, which partials the air damps, how pitch bends with loudness.
   Every mode is a "magic circle" oscillator: y -= e*x; x += e*y; with e = 2*sin(pi*f/sr). It cannot blow up below Nyquist.
   Resonator and body are joined by a spring, so force flows both ways and the system stays passive. */
(function (root) {
  "use strict";

  // Mode frequency ratios and strike amplitudes. "main" is the mode that carries the played pitch.
  const RESONATORS = [
    { name: "Tine",     main: 0, r: [1, 6.267, 17.547, 34.386],                         a: [1, 0.5, 0.28, 0.15] },            // clamped-free beam
    { name: "Bar",      main: 0, r: [1, 2.756, 5.404, 8.933, 13.344, 18.638],           a: [1, 0.6, 0.4, 0.28, 0.2, 0.14] },   // free-free uniform bar
    { name: "Marimba",  main: 0, r: [1, 4, 10, 18.2],                                   a: [1, 0.45, 0.25, 0.12] },            // undercut, tuned bar
    { name: "String",   main: 0, r: [1, 2, 3, 4, 5, 6, 7, 8],                           a: [1, 0.7, 0.5, 0.4, 0.32, 0.26, 0.22, 0.18] },
    { name: "Tube",     main: 0, r: [1, 3, 5, 7, 9, 11, 13, 15],                        a: [1, 0.5, 0.33, 0.25, 0.2, 0.16, 0.14, 0.12] }, // closed pipe
    { name: "Membrane", main: 0, r: [1, 1.593, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501], a: [1, 0.8, 0.6, 0.5, 0.4, 0.35, 0.3, 0.25] },
    { name: "Plate",    main: 0, r: [1, 2.081, 3.414, 3.893, 4.996, 5.953, 6.819, 8.279], a: [1, 0.8, 0.65, 0.55, 0.45, 0.4, 0.33, 0.28] }, // clamped disc
    { name: "Bell",     main: 1, r: [0.5, 1, 1.2, 1.5, 2, 2.5, 3, 4],                   a: [0.6, 1, 0.7, 0.4, 0.8, 0.4, 0.35, 0.25] },   // hum, prime, tierce, quint, nominal...
    // Objects with no earthly counterpart: invented overtone laws.
    { name: "Phi rod",  main: 0, r: [1, 1.618, 2.618, 4.236, 6.854, 11.09, 17.944, 29.034], a: [1, 0.8, 0.65, 0.5, 0.4, 0.3, 0.22, 0.16] }, // powers of the golden ratio
    { name: "Prime bar", main: 0, r: [1, 1.5, 2.5, 3.5, 5.5, 6.5, 8.5, 9.5],            a: [1, 0.7, 0.6, 0.5, 0.4, 0.33, 0.27, 0.22] },  // primes over two
    { name: "Root plate", main: 0, r: [1, 1.414, 1.732, 2, 2.236, 2.449, 2.646, 2.828], a: [1, 0.75, 0.65, 0.6, 0.5, 0.45, 0.4, 0.35] }, // square roots: a tight cluster
    { name: "Mirror string", main: 0, r: [1, 2, 3, 4, 0.5, 0.3333, 0.25, 5],            a: [1, 0.6, 0.4, 0.3, 0.5, 0.35, 0.25, 0.2] }    // harmonics and their undertones
  ];
  // Body mode sets: frequency in Hz (first is the lowest resonance), T60 in seconds. Voiced by design, not measured.
  const M = [1, 1.593, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501], PL = [1, 2.081, 3.414, 3.893, 4.996, 5.953, 6.819, 8.279];
  const BODIES = [
    { name: "Wood box",  g: 1,    f: [190, 410, 585, 790, 1120, 1480, 1990, 2750],   t: [0.10, 0.09, 0.08, 0.07, 0.06, 0.05, 0.045, 0.04] },
    { name: "Gourd",     g: 0.5,    f: [140, 330, 520, 760, 1050, 1400, 1900, 2500],   t: [0.22, 0.14, 0.10, 0.08, 0.06, 0.05, 0.04, 0.035] },
    { name: "Clay pot",  g: 0.55,    f: [110, 240, 610, 980, 1500, 2100, 2900, 3800],   t: [0.35, 0.20, 0.07, 0.06, 0.05, 0.04, 0.035, 0.03] },
    { name: "Tin can",   g: 2.5,    f: [420, 780, 1130, 1650, 2210, 2900, 3700, 4800], t: [0.25, 0.22, 0.20, 0.17, 0.15, 0.13, 0.12, 0.10] },
    { name: "Skin drum", g: 0.4,    f: M.map(function (x) { return 160 * x; }),        t: [0.32, 0.26, 0.2, 0.18, 0.15, 0.13, 0.11, 0.1] },
    { name: "Gong",      g: 0.6,    f: PL.map(function (x) { return 220 * x; }),       t: [1.6, 1.4, 1.2, 1.0, 0.9, 0.8, 0.7, 0.6] },
    { name: "Pipe",      g: 0.6,    f: [150, 450, 750, 1050, 1350, 1650, 1950, 2250],  t: [0.22, 0.2, 0.18, 0.16, 0.14, 0.12, 0.1, 0.09] }
  ];
  const EXCITERS = ["Thumb", "Felt mallet", "Stick", "Brush", "Bow"];
  const DRIVES = ["Warm", "Fold", "Rectify"];

  // Tine pull: every note has an amount (0..1) and a seed. The seed fixes a direction through parameter space;
  // the amount is how far that note has travelled along it, away from the universal patch.
  // [key, min, max, reach] where reach is the share of the range a full pull can cover.
  const MUT = [["hard", 0, 1, 0.55], ["decay", 0.2, 8, 0], ["material", 0.2, 1.6, 0.5], ["stretch", 0.5, 1.3, 0.3], ["tink", 0, 1, 0.6],
    ["warp", 0.4, 1.8, 0.35], ["air", 0, 1, 0.7], ["restless", 0, 1, 0.7], ["bend", -1, 1, 0.45], ["size", 0.5, 2, 0.3], ["ring", 0.2, 3, 0.35],
    ["knock", 0, 1, 0.5], ["give", 0, 1, 0.1], ["mix", 0, 1, 0.45], ["drive", 0, 1, 0.6], ["driveTone", 0, 1, 0.45]];
  const MUTC = [["exciter", 5], ["resonator", 12], ["body", 7], ["driveType", 3]];   // object types change only on longer pulls
  function h32(a, b) {
    let h = (Math.imul(a ^ 0x9e3779b9, 2654435761) ^ Math.imul((b + 0x7f4a7c15) | 0, 2246822519)) >>> 0;
    h ^= h >>> 15; h = Math.imul(h, 2246822519) >>> 0; h ^= h >>> 13; h = Math.imul(h, 3266489917) >>> 0; h ^= h >>> 16;
    return (h >>> 0) / 4294967296;
  }
  function mutate(P, amt, seed, out) {
    out = out || {};
    for (let i = 0; i < MUT.length; i++) {
      const m = MUT[i], k = m[0]; let v = P[k];
      if (amt > 0) {
        const d = h32(seed, i) * 2 - 1;
        if (k === "decay") v *= Math.pow(2, d * amt * 1.6); else v += d * amt * m[3] * (m[2] - m[1]);
        v = v < m[1] ? m[1] : v > m[2] ? m[2] : v;
      }
      out[k] = v;
    }
    for (let i = 0; i < MUTC.length; i++) {
      const k = MUTC[i][0]; let v = P[k] | 0;
      if (amt > 0.3 + 0.6 * h32(seed, 100 + i)) v = Math.floor(h32(seed, 200 + i) * MUTC[i][1]) % MUTC[i][1];
      out[k] = v;
    }
    return out;
  }

  function createEngine(sr) {
    const NV = 16, NM = 8, NB = 8, NZ = 5, SH = NV * NB; // SH = offset of the shared body
    const BODY_WL = [1, 0.8, -0.7, 0.6, 0.5, -0.45, 0.4, 0.3];
    const BODY_WR = [1, -0.7, 0.8, 0.5, -0.6, 0.45, 0.3, -0.4];
    const BUZZ_R = [1, 1.47, 2.09, 2.83, 3.71];
    const SPRING = 0.02;   // coupling spring stiffness as a fraction of the resonator's own; pre-compensated so pitch holds
    const BODY_GAIN = 6, FOLLOW_GAIN = 1, KNOCK_GAIN = 0.008, BUZZ_GAIN = 0.35, MASTER = 0.45;
    const E_REF = 2 * Math.sin(Math.PI * 500 / sr);

    const P = {
      exciter: 0,      // index into EXCITERS
      hard: 0.6,       // 0 soft .. 1 hard
      resonator: 0,    // index into RESONATORS
      decay: 2.4,      // seconds, T60 of the main mode at A3
      material: 0.6,   // how much faster overtones die (0.3 steel .. 1.5 wood)
      stretch: 1,      // scales how far the overtones sit from the fundamental
      tink: 0.5,       // level of the overtones
      drift: 0,        // per-note detune, cents (0 = exact 12-TET)
      body: 0,         // index into BODIES
      follow: 0,       // 0 = one shared body at fixed pitch; 1 = a body per note, tuned to the note
      size: 1, ring: 0.6, knock: 0.35,
      give: 0.08,      // body mass ratio: 0 = rigid body (one-way), higher = body pushes back
      mix: 0.45,       // 0 resonator only .. 1 body only
      buzz: 0, buzzSens: 0.5, buzzTone: 1,
      warp: 1,         // overtone law: every ratio is raised to this power (1 = earthly)
      air: 0,          // 0 = highs die first (Earth) .. 1 = lows die first, the note ends as shimmer
      restless: 0,     // overtones wander in pitch and swell in level; the played pitch holds still
      bend: 0,         // pitch follows loudness: + sharp while loud, - flat while loud; settles on pitch
      drive: 0, driveType: 0, driveTone: 0.7,
      driveWhere: 0,   // 0 = between resonator and body, per note (the body rings the grit); 1 = on the output
      revMix: 0.18, revSize: 1, revDecay: 2.2,
      revTone: 0.35,   // + highs die first in the tail, - lows die first
      revMod: 0.2,
      letRing: 1, vol: 0.7,
      pullScale: 1,    // scales every tine pull at once: 0 = all notes on the universal patch
      pitchBend: 0     // semitones, from the pitch wheel
    };

    const vx = new Float64Array(NV * NM), vy = new Float64Array(NV * NM);
    const ve = new Float64Array(NV * NM), vr = new Float64Array(NV * NM), va = new Float64Array(NV * NM);
    const ve0 = new Float64Array(NV * NM), vw = new Float64Array(NV * NM).fill(1);
    const V = [];
    for (let i = 0; i < NV; i++) V.push({ active: false, held: false, note: -1, age: 0, kappa: 0, drive: 0, pulseN: 0, pulsePos: 0, gain: 0,
      nEnv: 0, nDec: 0, nGain: 0, lp: 0, lpC: 1, bow: false, panL: 0.7, panR: 0.7, damp: 1, bg: 1, main: 0, t: 0, ph: 0, dLp: 0, dDc: 0,
      rho: 0, knock: 0, tb: 1, send: 0, bend: 0, rest: 0, dOn: false, dType: 0, dG: 1, dWet: 0, dMake: 1, dC: 1 });
    const tineAmt = new Float32Array(128), tineSeed = new Uint32Array(128), Q = {};
    for (let i = 0; i < 128; i++) tineSeed[i] = i * 7919 + 1;
    const bx = new Float64Array(SH + NB), by = new Float64Array(SH + NB), bE = new Float64Array(SH + NB), bR = new Float64Array(SH + NB), bW = new Float64Array(SH + NB);
    const zx = new Float64Array(NZ), zy = new Float64Array(NZ), zE = new Float64Array(NZ), zR = new Float64Array(NZ);
    let clock = 0, cPrev = 0, seed = 22222, tick = 0, volS = P.vol, peak = 0;
    // reverb: 8 delay lines in a feedback network
    const RN = 8, RLEN = [1423, 1637, 1877, 2099, 2351, 2659, 2903, 3181], rScale = sr / 48000;
    let RB = 16384; while (RB < 3181 * 2.2 * rScale + 128) RB *= 2;
    const rbuf = []; for (let i = 0; i < RN; i++) rbuf.push(new Float32Array(RB));
    const rCur = new Float64Array(RN), rLp = new Float64Array(RN), rOut = new Float64Array(RN), rG = new Float64Array(RN), rModv = new Float64Array(RN);
    for (let i = 0; i < RN; i++) rCur[i] = RLEN[i] * rScale;
    let rIdx = 0, rT = 0, rOn = false;
    const oLp = [0, 0], oDc = [0, 0];
    const REL = Math.exp(-6.9078 / (0.12 * sr)), BOW_ATK = 1 - Math.exp(-1 / (0.06 * sr)), BOW_REL = 1 - Math.exp(-1 / (0.09 * sr));

    function rnd() { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 2147483648 - 1; }
    function hash(n) { let h = Math.imul(n, 2654435761) >>> 0; h ^= h >>> 15; h = Math.imul(h, 2246822519) >>> 0; h ^= h >>> 13; return (h >>> 0) / 2147483648 - 1; }
    function eOf(f) { return 2 * Math.sin(Math.PI * Math.min(f, 0.45 * sr) / sr); }
    function rOf(t60) { return Math.exp(-6.9078 / (Math.max(0.002, t60) * sr)); }
    function lerp(a, b, t) { return a + (b - a) * t; }
    function hannSpec(u) { // spectrum of a raised-cosine pulse, u = frequency * width
      if (Math.abs(u) < 1e-6) return 1;
      if (Math.abs(u - 1) < 1e-3) return 0.5;
      return Math.abs(Math.sin(Math.PI * u) / (Math.PI * u) / (1 - u * u));
    }
    function shape(u, type, G) {       // every shaper is bounded, so nothing downstream can run away
      if (type === 1) return Math.sin(G * u * 0.8);
      if (type === 2) return Math.abs(Math.tanh(G * u)) * 1.4;
      return Math.tanh(G * u);
    }
    function tuneBody(off, base, tScale, B, ring) {   // base = frequency of the lowest body mode
      for (let j = 0; j < NB; j++) {
        const f = base * B.f[j] / B.f[0];
        bW[off + j] = f < 0.45 * sr ? 1 : 0;
        bE[off + j] = eOf(f); bR[off + j] = rOf(B.t[j] * ring * tScale);
      }
    }
    function updateBody() { const B = BODIES[P.body] || BODIES[0]; tuneBody(SH, B.f[0] * P.size, 1, B, P.ring); }
    function updateBuzz() {
      for (let k = 0; k < NZ; k++) { zE[k] = eOf(1700 * P.buzzTone * BUZZ_R[k]); zR[k] = rOf(0.022 / (1 + 0.35 * k)); }
    }
    updateBody(); updateBuzz();

    function noteOn(note, vel) {
      let v = null;
      for (const c of V) if (c.active && c.note === note) { v = c; break; }   // same note: strike the same resonator again
      if (!v) for (const c of V) if (!c.active) { v = c; break; }
      if (!v) { v = V[0]; for (const c of V) if (c.age < v.age) v = c; }
      const vi = V.indexOf(v), i0 = vi * NM, b0 = vi * NB;
      mutate(P, tineAmt[note & 127] * P.pullScale, tineSeed[note & 127], Q);            // this note's own version of the patch
      const again = v.active && v.note === note, ex = Q.exciter | 0;
      const keep = again ? (ex === 0 ? 0.15 : ex === 4 ? 1 : 0.6) : 0;        // a thumb stops the tine first; a mallet mostly does not
      for (let i = 0; i < NM; i++) { vx[i0 + i] *= keep; vy[i0 + i] *= keep; }
      if (!again) for (let j = 0; j < NB; j++) { bx[b0 + j] = 0; by[b0 + j] = 0; }

      const T = RESONATORS[Q.resonator] || RESONATORS[0];
      const f0 = 440 * Math.pow(2, (note - 69 + P.drift * hash(note) / 100) / 12);
      const t1 = Q.decay * Math.pow(220 / f0, 0.4);
      const ratios = [];
      let lowest = 1e9;
      for (let i = 0; i < NM; i++) {
        let r = i < T.r.length ? Math.max(0.05, 1 + (T.r[i] - 1) * Q.stretch) : 0;
        if (r > 0) r = Math.max(0.125, Math.pow(r, Q.warp));                  // the overtone law
        ratios.push(r); if (r > 0 && f0 * r < lowest) lowest = f0 * r;
      }
      const eLow = eOf(lowest), et1 = eOf(f0);
      v.kappa = Math.min(SPRING * eLow * eLow, 0.01);
      v.drive = Math.min(SPRING * et1 * et1, 0.01) * E_REF / et1; // evens out how hard low and high notes push the body; still passive
      for (let i = 0; i < NM; i++) {
        const ratio = ratios[i], f = f0 * ratio;
        if (ratio === 0 || f > 0.45 * sr) { va[i0 + i] = 0; ve[i0 + i] = 0.1; vr[i0 + i] = 0; continue; }
        const et = eOf(f);
        ve0[i0 + i] = ve[i0 + i] = Math.sqrt(et * et - v.kappa); // subtract the coupling spring so the note lands on pitch
        // Earth: higher partials die sooner. Air at 1 turns the law over: the partials above the note outlive it.
        vr[i0 + i] = rOf(i === T.main ? t1 * (1 - 0.7 * Q.air) : Math.min(30, 4 * t1, t1 * Math.pow(ratio, Q.material * (2 * Q.air - 1))));
        vw[i0 + i] = 1;
        va[i0 + i] = i === T.main ? 1 : Math.min(2, T.a[i] * Q.tink * 2 * (1 + 1.5 * Q.air));
      }
      if (P.follow) {                                       // a tuned body rings far louder at resonance; level it by its ring time
        const ts = Math.pow(220 / f0, 0.3), B = BODIES[Q.body] || BODIES[0];
        tuneBody(b0, f0 * Q.size, ts, B, Q.ring);
        v.bg = FOLLOW_GAIN * 0.034 / (B.t[0] * Q.ring * ts) * Math.pow(f0 / 220, 0.2);
      } else v.bg = 1;

      // exciter: a force pulse, a noise burst, or sustained noise
      const h = Q.hard, amp = Math.pow(vel, 1.5);
      let width = 0, nLevel = 0, nTime = 0, cut = 20000;
      v.bow = false;
      if (ex === 0) width = Math.min(0.008, Math.max(0.0002, (1.15 - h) * (1.25 - 0.5 * vel) / f0));   // thumb: scales with the tine
      else if (ex === 1) width = lerp(0.006, 0.0008, h) * (1.2 - 0.4 * vel);                              // felt: contact time set by the mallet
      else if (ex === 2) { width = lerp(0.0012, 0.00015, h) * (1.2 - 0.4 * vel); nLevel = 0.25 + 0.5 * h; nTime = 0.004; cut = lerp(2500, 12000, h); }
      else if (ex === 3) { width = 0; nLevel = 1; nTime = lerp(0.07, 0.012, h); cut = lerp(900, 9000, h); }
      else { width = 0; v.bow = true; cut = lerp(500, 9000, h); }
      if (width > 0) {
        v.pulseN = Math.max(2, Math.round(width * sr)); v.pulsePos = 0;
        v.gain = amp / Math.max(0.3, hannSpec(f0 * v.pulseN / sr));
      } else { v.pulseN = 0; v.pulsePos = 0; v.gain = 0; }
      v.lpC = 1 - Math.exp(-2 * Math.PI * Math.min(cut, 0.45 * sr) / sr); v.lp = again ? v.lp : 0;
      if (v.bow) { v.nGain = amp * 1.3 * Math.sqrt(13.8 / (Math.max(0.2, t1) * sr)); v.nDec = 1; if (!again) v.nEnv = 0; }
      else if (nLevel > 0) { v.nEnv = 1; v.nDec = Math.exp(-3 / (nTime * sr)); v.nGain = amp * nLevel * 3 / Math.sqrt(nTime * sr); }
      else { v.nEnv = 0; v.nGain = 0; v.nDec = 0; }

      const side = (note & 1) ? 1 : -1, amt = Math.min(1, Math.abs(note - 60) / 24) * 0.45 + 0.1;
      const th = (1 + side * amt) * Math.PI / 4;             // notes alternate left and right, as kalimba tines do
      v.panL = Math.cos(th); v.panR = Math.sin(th);
      v.active = true; v.held = true; v.note = note; v.age = ++clock; v.damp = 1;
      v.main = T.main; v.ph = hash(note + 77) * 6.283; if (!again) { v.t = 0; v.dLp = 0; v.dDc = 0; }
      // latch the per-note settings the audio loop reads
      v.rho = Q.give; v.knock = Q.knock * KNOCK_GAIN; v.bend = Q.bend; v.rest = Q.restless;
      v.tb = Math.cos(Q.mix * Math.PI / 2); v.send = Math.sin(Q.mix * Math.PI / 2);
      const dT = Q.driveType | 0;
      v.dOn = Q.drive > 0.001; v.dType = dT; v.dG = 1 + Q.drive * Q.drive * (dT === 2 ? 8 : 40); v.dWet = Math.min(1, Q.drive * 4);
      v.dMake = (dT === 1 ? 0.75 : dT === 2 ? 0.8 : 1) / (1 + Q.drive * (dT === 1 ? 0.6 : 1.4));
      v.dC = 1 - Math.exp(-2 * Math.PI * Math.min(0.45 * sr, 500 * Math.pow(36, Q.driveTone)) / sr);
    }
    function noteOff(note) {
      for (const v of V) if (v.active && v.note === note) { v.held = false; if (!P.letRing) v.damp = REL; }
    }
    function setParam(k, val) {
      if (!(k in P)) return;
      P[k] = val;
      if (k === "follow") { bx.fill(0); by.fill(0); updateBody(); }
      if (k === "size" || k === "ring" || k === "body") updateBody();
      if (k === "buzzTone") updateBuzz();
      if (k === "letRing" && !val) for (const v of V) if (v.active && !v.held) v.damp = REL;
    }
    function setTine(note, amount, seed) {
      note &= 127; tineAmt[note] = amount < 0 ? 0 : amount > 1 ? 1 : amount;
      if (seed !== undefined) tineSeed[note] = seed >>> 0;
    }
    function reset() {
      vx.fill(0); vy.fill(0); bx.fill(0); by.fill(0); zx.fill(0); zy.fill(0); cPrev = 0;
      for (let i = 0; i < RN; i++) { rbuf[i].fill(0); rLp[i] = 0; } oLp[0] = oLp[1] = oDc[0] = oDc[1] = 0;
      for (const v of V) { v.active = false; v.held = false; v.pulseN = 0; v.nEnv = 0; v.bow = false; }
    }

    function process(L, R, n) {
      const follow = !!P.follow;
      const bb = BODY_GAIN * (follow ? 1 : (BODIES[P.body] || BODIES[0]).g);
      const sens = Math.pow(40, P.buzzSens), buzzOn = P.buzz > 0.001;
      // drive
      const dType = P.driveType | 0, dBody = !P.driveWhere, dOut = P.drive > 0.001 && !!P.driveWhere;
      const dG = 1 + P.drive * P.drive * (dType === 2 ? 8 : 40), dWet = Math.min(1, P.drive * 4);
      const dMake = (dType === 1 ? 0.75 : dType === 2 ? 0.8 : 1) / (1 + P.drive * (dType === 1 ? 0.6 : 1.4));
      const dC = 1 - Math.exp(-2 * Math.PI * Math.min(0.45 * sr, 500 * Math.pow(36, P.driveTone)) / sr), dcC = 2 * Math.PI * 25 / sr;
      // the lines above set the output drive from the universal patch; a drive into the body is per note
      // reverb
      const rev = P.revMix > 0.001;
      if (rev && !rOn) { for (let i = 0; i < RN; i++) { rbuf[i].fill(0); rLp[i] = 0; } }
      rOn = rev;
      const rTone = P.revTone, rC = 1 - Math.exp(-2 * Math.PI * (rTone >= 0 ? Math.min(0.45 * sr, 16000 * Math.pow(0.05, rTone)) : 500) / sr);
      const rShelf = rTone < 0 ? -rTone * 0.3 : 0;
      if (rev) for (let i = 0; i < RN; i++) rG[i] = Math.pow(10, -3 * rCur[i] / (Math.max(0.1, P.revDecay) * sr));
      for (let s = 0; s < n; s++) {
        if ((tick & 31) === 0) {                                // control rate: bend, wander, swell, reverb drift
          const wheel = Math.pow(2, P.pitchBend / 12);
          for (let vi = 0; vi < NV; vi++) {
            const v = V[vi]; if (!v.active) continue;
            const i0 = vi * NM, m = i0 + v.main;
            const bf = wheel * (1 + v.bend * 0.122 * Math.min(1, Math.sqrt(vx[m] * vx[m] + vy[m] * vy[m]))), restOn = v.rest > 0.001;
            v.t += 32 / sr;
            for (let i = 0; i < NM; i++) {
              if (va[i0 + i] === 0) continue;
              let e = ve0[i0 + i] * bf, w = 1;
              if (restOn && i !== v.main) {
                const a = 6.283 * v.t * (0.23 + 0.17 * i) + v.ph + i * 2.1;
                e *= 1 + v.rest * 0.025 * Math.sin(a);
                w = 1 + v.rest * 0.85 * Math.sin(a * 0.63 + i);
              }
              ve[i0 + i] = e < 1.9 ? e : 1.9; vw[i0 + i] = w;
            }
          }
          if (rev) { rT += 32 / sr; for (let i = 0; i < RN; i++) rModv[i] = i < 4 ? P.revMod * 14 * rScale * Math.sin(6.283 * rT * (0.31 + 0.23 * i) + i) : 0; }
        }
        let ubS = 0;
        if (!follow) for (let j = 0; j < NB; j++) ubS += bx[SH + j];
        let force = 0, tl = 0, tr = 0, utAll = 0, ubAll = ubS, bl = 0, br = 0;
        for (let vi = 0; vi < NV; vi++) {
          const v = V[vi]; if (!v.active) continue;
          const i0 = vi * NM, b0 = vi * NB;
          let ub = ubS;
          if (follow) { ub = 0; for (let j = 0; j < NB; j++) ub += bx[b0 + j]; ubAll += ub; }
          let ut = 0; for (let i = 0; i < NM; i++) ut += vx[i0 + i];
          let exc = 0;
          if (v.pulsePos < v.pulseN) { exc = v.gain * (1 - Math.cos(2 * Math.PI * (v.pulsePos + 0.5) / v.pulseN)) / v.pulseN; v.pulsePos++; }
          if (v.bow) { v.nEnv += ((v.held ? 1 : 0) - v.nEnv) * (v.held ? BOW_ATK : BOW_REL); if (!v.held && v.nEnv < 1e-4) { v.bow = false; v.nEnv = 0; } }
          if (v.nEnv > 1e-5) { v.lp += v.lpC * (rnd() - v.lp); exc += v.lp * v.nEnv * v.nGain; if (!v.bow) v.nEnv *= v.nDec; }
          const dv = dBody && v.dOn;
          const rho = dv && v.dType === 1 ? v.rho * (1 - v.dWet) : v.rho; // a folded drive flips sign, so the body must not push back through it
          const F = v.kappa * (rho * ub - ut);                // spring between resonator and body
          let o = 0;
          for (let i = 0; i < NM; i++) {
            const a = va[i0 + i]; if (a === 0) continue;
            const e = ve[i0 + i], r = vr[i0 + i] * v.damp;
            const y = vy[i0 + i] - e * vx[i0 + i] + F / e + exc * a;
            const x = vx[i0 + i] + e * y;
            vx[i0 + i] = x * r; vy[i0 + i] = y * r; o += x * vw[i0 + i]; // x, not y: in quadrature with the body so the two never cancel
          }
          tl += o * v.panL * v.tb; tr += o * v.panR * v.tb; utAll += ut;
          let push = ut;
          if (dv) {                                           // distort what this note sends into the body
            let sh = shape(ut, v.dType, v.dG);
            if (v.dType === 2) { v.dDc += dcC * (sh - v.dDc); sh -= v.dDc; }
            v.dLp += v.dC * (sh * v.dMake - v.dLp);
            push = ut + v.dWet * (v.dLp - ut);
          }
          const f = v.send * (v.drive * (push - rho * ub) + exc * v.knock);
          if (follow) {
            let l1 = 0, r1 = 0;
            for (let j = 0; j < NB; j++) {
              if (bW[b0 + j] === 0) continue;
              const E = bE[b0 + j], rr = bR[b0 + j] * v.damp;
              const y = by[b0 + j] - E * bx[b0 + j] + f / E;
              const x = bx[b0 + j] + E * y;
              bx[b0 + j] = x * rr; by[b0 + j] = y * rr;
              l1 += y * BODY_WL[j]; r1 += y * BODY_WR[j];
            }
            bl += l1 * v.bg; br += r1 * v.bg;
          } else force += f;
        }
        if (!follow) for (let j = 0; j < NB; j++) {
          if (bW[SH + j] === 0) continue;
          const E = bE[SH + j];
          const y = by[SH + j] - E * bx[SH + j] + force / E;
          const x = bx[SH + j] + E * y;
          bx[SH + j] = x * bR[SH + j]; by[SH + j] = y * bR[SH + j];
          bl += y * BODY_WL[j]; br += y * BODY_WR[j];
        }
        let zl = 0, zr = 0;
        if (buzzOn) {                                           // loose cap on the board: only touches past a threshold
          let c = (utAll + ubAll) * sens - 1; c = c > 0 ? Math.tanh(c) : 0;
          const zin = (c - cPrev) * 0.6 + c * rnd() * 0.25; cPrev = c;
          for (let k = 0; k < NZ; k++) {
            const y = zy[k] - zE[k] * zx[k] + zin;
            const x = zx[k] + zE[k] * y;
            zx[k] = x * zR[k]; zy[k] = y * zR[k];
            if (k & 1) zr += y; else zl += y;
          }
          const m = (zl + zr) * 0.6; zl = (zl + m) * P.buzz * BUZZ_GAIN; zr = (zr + m) * P.buzz * BUZZ_GAIN;
        }
        let ml = tl + bb * bl + zl, mr = tr + bb * br + zr;
        if (dOut) {
          let a = shape(ml, dType, dG), b = shape(mr, dType, dG);
          if (dType === 2) { oDc[0] += dcC * (a - oDc[0]); a -= oDc[0]; oDc[1] += dcC * (b - oDc[1]); b -= oDc[1]; }
          oLp[0] += dC * (a * dMake - oLp[0]); oLp[1] += dC * (b * dMake - oLp[1]);
          ml += dWet * (oLp[0] - ml); mr += dWet * (oLp[1] - mr);
        }
        if (rev) {
          const inp = (ml + mr) * 0.5; let sum = 0;
          for (let i = 0; i < RN; i++) {
            rCur[i] += (RLEN[i] * rScale * P.revSize - rCur[i]) * 0.0004;   // gliding size: the tail bends as it resizes
            const pos = rIdx - rCur[i] - rModv[i] - 16 * rScale + RB, ip = Math.floor(pos), fr = pos - ip, buf = rbuf[i];
            const o = buf[ip & (RB - 1)] * (1 - fr) + buf[(ip + 1) & (RB - 1)] * fr;
            rOut[i] = o; sum += o;
          }
          sum *= 0.25;
          for (let i = 0; i < RN; i++) {
            let fb = rOut[i] - sum;                                           // Householder mix: lossless before the gains
            rLp[i] += rC * (fb - rLp[i]); fb = rTone >= 0 ? rLp[i] : fb - rShelf * rLp[i];
            rbuf[i][rIdx] = (i & 2 ? -inp : inp) * 0.5 + fb * rG[i] + 1e-20;
          }
          rIdx = (rIdx + 1) & (RB - 1);
          const k = P.revMix * 0.5;
          ml += k * (rOut[0] - rOut[2] + rOut[4] - rOut[6]); mr += k * (rOut[1] - rOut[3] + rOut[5] - rOut[7]);
        }
        volS += (P.vol - volS) * 0.001;
        const g = volS * MASTER;
        let l = g * ml, r2 = g * mr;
        const pk = Math.max(Math.abs(l), Math.abs(r2)); if (pk > peak) peak = pk;
        if (!(pk < 1e6)) { reset(); l = 0; r2 = 0; }          // NaN / runaway guard
        L[s] = Math.tanh(l); R[s] = Math.tanh(r2);
        if ((++tick & 255) === 0) {                             // free silent voices, flush denormals
          for (let vi = 0; vi < NV; vi++) {
            const v = V[vi]; if (!v.active || v.pulsePos < v.pulseN || v.bow || v.nEnv > 1e-5) continue;
            let en = 0;
            for (let i = 0; i < NM; i++) en += vx[vi * NM + i] * vx[vi * NM + i] + vy[vi * NM + i] * vy[vi * NM + i];
            if (follow) for (let j = 0; j < NB; j++) en += bx[vi * NB + j] * bx[vi * NB + j] + by[vi * NB + j] * by[vi * NB + j];
            if (en < 1e-12) { v.active = false; for (let i = 0; i < NM; i++) { vx[vi * NM + i] = 0; vy[vi * NM + i] = 0; } }
          }
          for (let j = 0; j < SH + NB; j++) if (Math.abs(bx[j]) + Math.abs(by[j]) < 1e-18) { bx[j] = 0; by[j] = 0; }
          for (let k = 0; k < NZ; k++) if (Math.abs(zx[k]) + Math.abs(zy[k]) < 1e-18) { zx[k] = 0; zy[k] = 0; }
        }
      }
    }
    return { noteOn, noteOff, setParam, setTine, reset, process, params: P, debugPeak() { const p = peak; peak = 0; return p; } };
  }
  createEngine.RESONATORS = RESONATORS.map(function (t) { return { name: t.name, r: t.r.slice() }; });
  createEngine.BODIES = BODIES.map(function (b) { return { name: b.name, f0: b.f[0] }; });
  createEngine.EXCITERS = EXCITERS.slice();
  createEngine.DRIVES = DRIVES.slice();
  createEngine.mutate = mutate;
  root.createKalimbaEngine = createEngine;
})(typeof globalThis !== "undefined" ? globalThis : this);
