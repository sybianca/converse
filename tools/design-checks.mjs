// SPDX-License-Identifier: AGPL-3.0-only
// Numbers behind docs/ARCHITECTURE.md and docs/SPEC.md. Small models, not the engine: they check the reasoning.
// Usage: node tools/design-checks.mjs
import { readFileSync } from 'node:fs';
const html = readFileSync(new URL('../docs/ui/mockup.html', import.meta.url), 'utf8');
const clamp = (x, a = 0, b = 1) => Math.min(b, Math.max(a, x));
export const Ducker = new Function('clamp', html.match(/class Ducker\{[\s\S]*?\n take\(\)[^\n]*\}\}/)[0] + ';return Ducker')(clamp);
const dB = x => 20 * Math.log10(Math.max(x, 1e-12));
const print = (title, rows) => { console.log('\n' + title); console.table(rows); };
let seed = 1;
const noise = () => { seed = Math.imul(seed, 1664525) + 1013904223 | 0; return seed / 2147483648; };
const softClip = (x, knee = .5, ceil = 1) => { const a = Math.abs(x); return a <= knee ? x : Math.sign(x) * (knee + (ceil - knee) * Math.tanh((a - knee) / (ceil - knee))); };

// 1. Zero latency: conversions outside the loop cost D host samples. The output head reads the line D early.
{
  const rows = [], D = 48;
  for (const T of [882, 960, 18000]) {
    const N = T * 5 + 100, up = new Float64Array(N), line = new Float64Array(N), out = new Float64Array(N);
    up[D] = 1; // the impulse at 0, late by D (both conversions lumped together)
    for (let n = 0; n < N; n++) { line[n] = up[n] + .5 * (line[n - T] || 0); out[n] = line[n - (T - D)] || 0; }
    rows.push({ T, repeats: [...out.keys()].filter(i => out[i]).slice(0, 4).join(' '), exact: [1, 2, 3, 4].every(k => out[k * T] === .5 ** (k - 1)) });
  }
  print('1. Repeat positions, samples, with D = 48 deducted from the output head', rows);
}

// 2. Quantiser in the loop: rounding keeps a residue for ever, truncating the magnitude does not.
{
  const run = q => { const T = 100, line = new Float64Array(T); for (let i = 0; i < T; i++) line[i] = .5 * Math.sin(i * .4); let p = 0, lastLoud = 0; for (let n = 0; n < 200000; n++) { line[p] = q(.97 * line[p]); if (line[p]) lastLoud = n; p = (p + 1) % T; } return { residue: dB(Math.max(...line.map(Math.abs))).toFixed(1), 'last non-zero pass': Math.floor(lastLoud / T) }; };
  const s = 1 / 2048; // 12 bits
  print('2. Loop at 97 %, 12 bits, 2000 passes (residue in dBFS, -240 = exact zero)', { round: run(x => Math.round(x / s) * s), truncate: run(x => Math.trunc(x / s) * s) });
  const mu = 255, comp = x => Math.sign(x) * Math.log1p(mu * Math.abs(x)) / Math.log1p(mu), expand = y => Math.sign(y) * Math.expm1(Math.abs(y) * Math.log1p(mu)) / mu;
  print('   Smallest level kept by a companded converter (mu = 255)', [12, 10, 8, 6].map(b => ({ bits: b, 'floor dBFS': dB(expand(1 / 2 ** (b - 1))).toFixed(1) })));
  let worst = 0; for (let i = 1; i <= 1e5; i++) { const x = i / 1e5, y = expand(Math.trunc(comp(x) * 32) / 32); worst = Math.max(worst, y / x); }
  console.log('   largest gain of the 6-bit companded truncation:', worst.toFixed(6));
}

// 3. Feedback 125 %, very resonant filter in the loop, then Feedback at 0. Peak-normalised filter or not.
{
  const run = (normalise, sr = 48000) => {
    const T = Math.round(.1 * sr), line = new Float64Array(T), g = Math.tan(Math.PI * 900 / sr), Q = 20, k = 1 / Q;
    let ic1 = 0, ic2 = 0, p = 0, peak = 0, dcx = 0, dcy = 0, filterPeak = 0, sumAbs = 0, end = 0;
    const pole = Math.exp(-2 * Math.PI * 5 / sr), stop = 12 * sr, N = stop + sr;
    for (let n = 0; n < N; n++) {
      const t = n / sr, x = t < 1 ? .5 * noise() : 0, fb = n < stop ? 1.25 : 1.25 * Math.max(0, 1 - (n - stop) / (.02 * sr));
      const v0 = x + fb * line[p], a1 = 1 / (1 + g * (g + k)), v3 = v0 - ic2, v1 = a1 * (ic1 + g * v3), v2 = ic2 + g * v1;
      ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
      let y = v2 * (normalise ? 1 / Q : 1); filterPeak = Math.max(filterPeak, Math.abs(y));
      const h = (y - dcx) * (1 + pole) / 2 + pole * dcy; dcx = y; dcy = h;
      y = softClip(h); line[p] = y; p = (p + 1) % T; peak = Math.max(peak, Math.abs(y));
      if (n >= stop + .2 * sr && n < stop + .3 * sr) end = Math.max(end, Math.abs(y));
      if (n > stop - sr && n < stop) sumAbs = Math.max(sumAbs, Math.abs(y));
    }
    return { 'line peak': peak.toFixed(3), 'before the clip dBFS': dB(filterPeak).toFixed(1), 'held level dBFS': dB(sumAbs).toFixed(1), '200 to 300 ms after Feedback 0, dBFS': dB(end).toFixed(1) };
  };
  print('3. Low-pass at 900 Hz, Q 20, in the loop at 125 %, Time 100 ms', { 'peak normalised': run(true), 'not normalised': run(false) });
}

// 4. How long the echo lasts once Feedback comes down: passes to lose 90 dB, then seconds.
print('4. Passes to lose 90 dB, and seconds at 375 ms and 2 s', [0, 25, 50, 80, 95, 99].map(f => { const n = f ? Math.ceil(90 / -dB(f / 100)) + 1 : 1; return { feedback: f, passes: n, 's at 375 ms': (n * .375).toFixed(1), 's at 2 s': n * 2 }; }));

// 5. A shorter Time minimum in Clean: what a fixed small loss per pass becomes.
print('5. Cost of a shorter Time, 48 kHz (D = 48)', [20, 10, 5, 2].map(t => ({ 'Time ms': t, 'passes per second': 1000 / t, '0.01 dB per pass, dB/s': (10 / t).toFixed(1), 'T60 at 99 %, s': (t / 1000 * 60 / -dB(.99)).toFixed(1), 'samples after deduction': t * 48 - 48, 'comb pitch Hz': 1000 / t })));

// 6. Release: does the echo stay down between the notes of a slow phrase?
{
  const fs = 1000, rows = [];
  for (const [bpm, held] of [[120, .5], [90, .5], [60, .5], [60, .25], [40, .5]]) {
    const beat = 60 / bpm, row = { bpm, 'silence ms': Math.round(beat * (1 - held) * 1000) };
    for (const rel of [150, 500, 1000, 2000, 3000]) {
      const d = new Ducker(fs, { duck: 100, duck_dry: 0, duck_threshold: -18, duck_release: rel }); let least = 24;
      for (let n = 0; n < 8 * beat * fs; n++) { const u = (n / fs) % beat, x = u < beat * held ? .5 * Math.sin(2 * Math.PI * 110.3 * n / fs + 1) : 0, [g] = d.next(x, x); if (n > 2 * beat * fs) least = Math.min(least, -dB(g)); }
      row['R ' + rel] = least.toFixed(1);
    }
    rows.push(row);
  }
  print('6. Least reduction (dB) between notes held for half a beat (a quarter in row 4), full scale 24 dB', rows);
}

// 7. Time from one end to the other when reading speed is limited to 1/4 .. 4 times.
print('7. Glide with reading speed limited', [['2000 to 20 ms, speed 4', 1.98 / 3], ['20 to 2000 ms, speed 1/4', 1.98 / .75], ['20 to 2000 ms, speed 1/2', 1.98 / .5]].map(([move, s]) => ({ move, seconds: s.toFixed(2) })));
