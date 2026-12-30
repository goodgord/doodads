// SPDX-License-Identifier: GPL-3.0-only
// The whole instrument runs here, on the browser's audio thread. The page sends the controls in. The screen goes
// back about 60 times a second, and each song goes back when it is written to its place, so the page can save it.
class Doodads extends AudioWorkletProcessor {
  constructor(o) {
    super();
    const e = this.e = new WebAssembly.Instance(new WebAssembly.Module(o.processorOptions.wasm), {}).exports;
    const { songs, deck, old, seed } = o.processorOptions;
    for (const [i, b] of songs) if (i < e.places() && b.length <= e.song_bytes()) { this.mem(e.inbox_at(), b.length).set(b); e.store_load(i, b.length); }
    e.boot(seed, deck);
    if (old) this.add(old);
    this.t = 0; this.master = 0.8; this.gain = 0.8; this.deck = -1;
    this.port.onmessage = ({ data: m }) => {
      if (m.k === "key") e.key(m.i, m.on);
      else if (m.k === "button") e.button(m.i, m.on);
      else if (m.k === "enc") e.enc(m.i, m.n);
      else if (m.k === "master") this.master = m.v;
      else if (m.k === "demo") this.port.postMessage({ demo: e.demo() });
      else if (m.k === "open") this.open(m.b);
      else if (m.k === "save") this.save(m.all);
    };
    this.pass();
  }
  mem(at, n) { return new Uint8Array(this.e.memory.buffer, at, n); }
  add(b) {
    const size = this.e.song_bytes();
    if (b.length > size) return 0;
    this.mem(this.e.inbox_at(), b.length).set(b);
    return this.e.add(b.length);
  }
  open(b) {                     // a file holds one song or several, one after another
    let n = 0, all = 0;
    for (let i = 0, size; i < b.length || !all; i += size) {     // (songs differ in length: the first eight bytes tell)
      all++;
      size = i + 8 <= b.length ? this.e.size_of(...[i, i + 4].map((k) => b[k] | b[k + 1] << 8 | b[k + 2] << 16 | b[k + 3] << 24)) : 0;
      if (!size || i + size > b.length) break;
      n += this.add(b.subarray(i, i + size));
    }
    this.port.postMessage({ opened: n, of: all });
  }
  save(all) {
    const e = this.e, list = [];
    e.keep();
    if (all) { for (let i = 0, s; i < e.places() && (s = e.nth(i)) >= 0; i++) list.push(s); } else list.push(e.deck());
    const file = new Uint8Array(list.reduce((n, s) => n + e.store_size(s), 0));
    let at = 0;
    for (const s of list) { file.set(this.mem(e.store_at(s), e.store_size(s)), at); at += e.store_size(s); }
    const t = this.mem(e.title_at(), 24);
    this.port.postMessage({ file, title: all ? "All songs" : String.fromCharCode(...t.subarray(0, t.indexOf(0))) });
  }
  pass() {                      // what changed on the shelf goes to the page
    const e = this.e;
    for (let i; (i = e.store_fresh()) >= 0;) this.port.postMessage({ place: i, song: e.store_size(i) ? this.mem(e.store_at(i), e.store_size(i)).slice() : null });
    if (e.deck() !== this.deck) this.port.postMessage({ deck: this.deck = e.deck() });
  }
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
      this.pass();
      const px = new Uint16Array(e.memory.buffer, e.screen_at(), 57600).slice();
      this.port.postMessage({ px }, [px.buffer]);
    }
    return true;
  }
}
registerProcessor("doodads", Doodads);
