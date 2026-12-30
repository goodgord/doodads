// SPDX-License-Identifier: GPL-3.0-only
// The whole instrument runs here, on the browser's audio thread. The page sends the controls in. The screen goes
// back about 60 times a second, and the song goes back a second after it last changed so the page can save it.
class Doodads extends AudioWorkletProcessor {
  constructor(o) {
    super();
    const e = this.e = new WebAssembly.Instance(new WebAssembly.Module(o.processorOptions.wasm), {}).exports;
    e.boot(); e.warm();
    if (o.processorOptions.song) this.load(o.processorOptions.song);
    this.t = 0; this.saved = e.changes(); this.seen = this.saved; this.quiet = 0; this.master = 0.8; this.gain = 0.8;
    this.port.onmessage = ({ data: m }) => {
      if (m.k === "key") e.key(m.i, m.on);
      else if (m.k === "button") e.button(m.i, m.on);
      else if (m.k === "enc") e.enc(m.i, m.n);
      else if (m.k === "master") this.master = m.v;
      else if (m.k === "demo") { e.demo(); this.send(); }
      else if (m.k === "new") { e.boot(); this.send(); }
    };
  }
  bytes() { return new Uint8Array(this.e.memory.buffer, this.e.song_at(), this.e.song_bytes()); }
  load(b) {
    if (b.length > this.e.song_bytes()) return;
    new Uint8Array(this.e.memory.buffer, this.e.inbox_at(), b.length).set(b);
    this.e.load(b.length);
  }
  send() { this.saved = this.e.changes(); this.port.postMessage({ song: this.bytes().slice() }); }
  process(_, [out]) {
    const e = this.e, n = out[0].length, s = new Float32Array(e.memory.buffer, e.sound_at(), 256);
    e.render(n);
    for (let i = 0; i < n; i++) {
      this.gain += (this.master - this.gain) * 0.0045;
      out[0][i] = s[i] * this.gain;
      if (out[1]) out[1][i] = s[128 + i] * this.gain;
    }
    if ((this.t += n) >= 735) {
      const ms = Math.round(this.t / 44.1);
      this.t = 0;
      e.frame(ms);
      const c = e.changes();
      if (c !== this.seen) { this.seen = c; this.quiet = 0; } else this.quiet += ms;
      if (c !== this.saved && this.quiet > 1000) this.send();
      const px = new Uint16Array(e.memory.buffer, e.screen_at(), 57600).slice();
      this.port.postMessage({ px }, [px.buffer]);
    }
    return true;
  }
}
registerProcessor("doodads", Doodads);
