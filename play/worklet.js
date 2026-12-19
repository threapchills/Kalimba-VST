import "./engine.js";
class KalimbaProcessor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.engine = globalThis.createKalimbaEngine(sampleRate);
    this.spare = new Float32Array(128);
    this.port.onmessage = (ev) => {
      const m = ev.data, e = this.engine;
      if (m.t === "on") e.noteOn(m.n, m.v);
      else if (m.t === "off") e.noteOff(m.n);
      else if (m.t === "p") e.setParam(m.k, m.val);
      else if (m.t === "tine") e.setTine(m.n, m.a, m.s);
      else if (m.t === "reset") e.reset();
    };
  }
  process(inputs, outputs) {
    const o = outputs[0], n = o[0].length;
    if (this.spare.length < n) this.spare = new Float32Array(n);
    this.engine.process(o[0], o[1] || this.spare, n);
    return true;
  }
}
registerProcessor("kalimba", KalimbaProcessor);
