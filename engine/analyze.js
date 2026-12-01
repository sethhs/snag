const { execFileSync } = require("child_process");
const { Essentia, EssentiaWASM } = require("essentia.js");

const NOTE = { C: 0, "C#": 1, Db: 1, D: 2, "D#": 3, Eb: 3, E: 4, F: 5, "F#": 6, Gb: 6, G: 7, "G#": 8, Ab: 8, A: 9, "A#": 10, Bb: 10, B: 11 };
const TIE_FMAX = 1500;

function fft(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; }
  }
  for (let len = 2; len <= n; len <<= 1) {
    const ang = -2 * Math.PI / len, wr = Math.cos(ang), wi = Math.sin(ang);
    for (let i = 0; i < n; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < len / 2; k++) {
        const a = i + k, b = a + len / 2;
        const xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
        re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
        [cr, ci] = [cr * wr - ci * wi, cr * wi + ci * wr];
      }
    }
  }
}

function stft(y, n, hop, maxBin, fn) {
  const win = Float64Array.from({ length: n }, (_, i) => 0.5 - 0.5 * Math.cos(2 * Math.PI * i / (n - 1)));
  const re = new Float64Array(n), im = new Float64Array(n), mag = new Float64Array(maxBin);
  for (let s = 0; s + n <= y.length; s += hop) {
    for (let i = 0; i < n; i++) { re[i] = y[s + i] * win[i]; im[i] = 0; }
    fft(re, im);
    for (let k = 0; k < maxBin; k++) mag[k] = Math.hypot(re[k], im[k]);
    fn(mag);
  }
}

const fold = (b) => { while (b < 80) b *= 2; while (b >= 160) b /= 2; return b; };

function onsetAcf(y, sr, norm = false) {
  const hop = 128, n = 1024, maxBin = Math.ceil(TIE_FMAX * n / sr);
  const on = []; let prev = null;
  stft(y, n, hop, maxBin, (m) => {
    const s = Array.from(m, (v) => Math.log1p(100 * v));
    if (prev) { let f = 0; for (let k = 0; k < maxBin; k++) f += Math.max(s[k] - prev[k], 0); on.push(f); }
    prev = s;
  });
  const N = on.length, o = new Float64Array(N);
  for (let i = 0; i < N; i++) {
    let sum = 0; for (let j = Math.max(0, i - 16); j <= Math.min(N - 1, i + 15); j++) sum += on[j];
    o[i] = Math.max(on[i] - sum / 32, 0);
  }
  const acf = (l) => { let s = 0; for (let t = 0; t + l < N; t++) s += o[t] * o[t + l]; return norm ? s / (N - l) : s; };
  const fps = sr / hop;
  return (bpm) => { const L = fps * 60 / bpm, l0 = Math.floor(L), f = L - l0; return acf(l0) * (1 - f) + acf(l0 + 1) * f; };
}

function readWav(buf) {
  if (buf.toString("ascii", 0, 4) !== "RIFF" || buf.toString("ascii", 8, 12) !== "WAVE") return null;
  let fmt = null;
  for (let p = 12; p + 8 <= buf.length;) {
    const id = buf.toString("ascii", p, p + 4), size = buf.readUInt32LE(p + 4), body = p + 8;
    if (id === "fmt ") {
      let tag = buf.readUInt16LE(body);
      if (tag === 0xfffe) tag = buf.readUInt16LE(body + 24);
      fmt = { tag, ch: buf.readUInt16LE(body + 2), sr: buf.readUInt32LE(body + 4), bits: buf.readUInt16LE(body + 14) };
    } else if (id === "data" && fmt) {
      const pcm16 = fmt.tag === 1 && fmt.bits === 16, f32 = fmt.tag === 3 && fmt.bits === 32;
      if (!pcm16 && !f32) return null;
      const bps = fmt.bits / 8, frames = Math.floor(Math.min(size, buf.length - body) / (bps * fmt.ch));
      const out = new Float32Array(frames);
      for (let i = 0; i < frames; i++) {
        let s = 0;
        for (let c = 0; c < fmt.ch; c++) {
          const o = body + (i * fmt.ch + c) * bps;
          s += pcm16 ? buf.readInt16LE(o) / 32768 : buf.readFloatLE(o);
        }
        out[i] = s / fmt.ch;
      }
      return { pcm: out, sr: fmt.sr };
    }
    p = body + size + (size & 1);
  }
  return null;
}

function load(file) {
  const wav = readWav(require("fs").readFileSync(file));
  if (wav && wav.sr === 44100) return wav.pcm;
  if (wav) {
    const r = wav.sr / 44100, n = Math.floor((wav.pcm.length - 1) / r), out = new Float32Array(n);
    for (let i = 0; i < n; i++) { const x = i * r, j = Math.floor(x), f = x - j; out[i] = wav.pcm[j] * (1 - f) + wav.pcm[j + 1] * f; }
    return out;
  }
  const bundled = require("path").join(__dirname, "..", "bin", "ffmpeg.exe");
  const raw = execFileSync(require("fs").existsSync(bundled) ? bundled : "ffmpeg", ["-v", "error", "-i", file, "-ac", "1", "-ar", "44100", "-f", "f32le", "-"], { maxBuffer: 1 << 30 });
  return new Float32Array(raw.buffer, raw.byteOffset, raw.length / 4);
}

const TEMPO = {
  degara: (e, sig) => fold(e.RhythmExtractor2013(sig, 208, "degara", 40).bpm),
  perc: (e, sig) => fold(e.PercivalBpmEstimator(sig).bpm),
  multi: (e, sig) => fold(e.RhythmExtractor2013(sig, 208, "multifeature", 40).bpm),
};

const related = (a, b) => [1.5, 2 / 3, 4 / 3, 0.75].some((q) => Math.abs(a * q - b) / b < 0.015);
const agree = (degara, perc) => Math.abs(degara - perc) / degara <= 0.02 || related(perc, degara);

function analyse(file, tempo, decoded) {
  const sr = 44100;
  const e = new Essentia(EssentiaWASM);
  const pcm = decoded || load(file);
  const half = new Float32Array(pcm.length >> 1);
  for (let i = 0; i < half.length; i++) half[i] = 0.5 * (pcm[2 * i] + pcm[2 * i + 1]);

  const sig = tempo ? null : e.arrayToVector(pcm);
  const get = (name) => (tempo && tempo[name] !== undefined ? tempo[name] : TEMPO[name](e, sig || e.arrayToVector(pcm)));
  const degara = get("degara"), perc = get("perc");
  let bpm = degara;
  if (agree(degara, perc)) bpm = perc;
  else {
    const multi = get("multi");
    if (Math.abs(perc - multi) / multi < 0.03) bpm = perc;
    else { const score = onsetAcf(half, sr / 2); if (score(perc) > score(degara)) bpm = perc; }
  }

  if (Math.abs(perc - bpm) / bpm >= 0.03) {
    const score = onsetAcf(half, sr / 2, true), rep = (b) => [1, 2, 4, 8].reduce((a, m) => a + score(b / m), 0);
    const coarse = bpm;
    for (let b = coarse - 1.5, best = rep(coarse); b <= coarse + 1.5; b += 0.02) { const v = rep(b); if (v > best) { best = v; bpm = b; } }
  } else bpm = perc;

  const kr = 16000, step = sr / kr, low = new Float32Array(Math.floor(pcm.length / step));
  for (let i = 0, g = 0; i < low.length; i++) { const end = Math.round((i + 1) * step); let s = 0, a = 0; for (; g < end && g < pcm.length; g++) { s += pcm[g]; a++; } low[i] = a ? s / a : 0; }
  const k = e.KeyExtractor(e.arrayToVector(low), true, 4096, 4096, 12, 3500, 60, 25, 0.2, "bgate", kr);
  return { bpm, tonic: NOTE[k.key], minor: k.scale === "minor" };
}

async function analyseParallel(file) {
  const { Worker } = require("worker_threads");
  const pcm = load(file);
  const shared = new Float32Array(new SharedArrayBuffer(pcm.length * 4));
  shared.set(pcm);
  const run = (name) => {
    const w = new Worker(__filename, { workerData: { name, pcm: shared } });
    return { w, done: new Promise((ok, fail) => { w.once("message", ok); w.once("error", fail); }) };
  };
  const jobs = { degara: run("degara"), perc: run("perc"), multi: run("multi") };
  const tempo = { degara: await jobs.degara.done, perc: await jobs.perc.done };
  if (agree(tempo.degara, tempo.perc)) jobs.multi.w.terminate();
  else tempo.multi = await jobs.multi.done;
  return analyse(file, tempo, pcm);
}

const wt = require("worker_threads");
if (!wt.isMainThread && wt.workerData) {
  const { name, pcm } = wt.workerData, e = new Essentia(EssentiaWASM);
  wt.parentPort.postMessage(TEMPO[name](e, e.arrayToVector(pcm)));
} else if (require.main === module)
  analyseParallel(process.argv[2]).then((r) => console.log(JSON.stringify(r)), (err) => { console.error(String(err)); process.exit(1); });
