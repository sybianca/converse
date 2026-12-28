// SPDX-License-Identifier: AGPL-3.0-only
// Drives docs/ui/mockup.html in a headless Chrome with real mouse and key events, then takes the captures.
// Usage: node tools/check-mockup.mjs [controls] [ducking] [captures]   No name: controls and ducking.
// The parts are independent: run them as separate processes at the same time. Needs Node 22+ and Chrome (CHROME=/path/to/chrome to override).
import { spawn } from 'node:child_process';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const parts = process.argv.slice(2).length ? process.argv.slice(2) : ['controls', 'ducking'];
const root = fileURLToPath(new URL('..', import.meta.url));
const page = pathToFileURL(join(root, 'docs/ui/mockup.html')).href;
const chrome = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const profile = mkdtempSync(join(tmpdir(), 'converse-mockup-'));
const child = spawn(chrome, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`,
  '--no-first-run', '--window-size=1100,1300', '--hide-scrollbars', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const browserUrl = await new Promise((ok, no) => {
  let s = '';
  child.stderr.on('data', d => { s += d; const m = s.match(/ws:\/\/\S+/); if (m) ok(m[0]); });
  child.on('exit', () => no(new Error('Chrome stopped: ' + s)));
});
const targets = await (await fetch(`http://${new URL(browserUrl).host}/json`)).json();
const ws = new WebSocket(targets.find(t => t.type === 'page').webSocketDebuggerUrl);
await new Promise(ok => { ws.onopen = ok; });
let id = 0;
const waiting = new Map(), errors = [], requests = [];
ws.onmessage = e => {
  const m = JSON.parse(e.data);
  if (m.id) { waiting.get(m.id)(m); waiting.delete(m.id); }
  if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description);
  if (m.method === 'Network.requestWillBeSent' && !/^(file|data|about):/.test(m.params.request.url)) requests.push(m.params.request.url);
};
const send = (method, params = {}) => new Promise((ok, no) => {
  waiting.set(++id, m => m.error ? no(new Error(method + ': ' + m.error.message)) : ok(m.result));
  ws.send(JSON.stringify({ id, method, params }));
});
const sleep = t => new Promise(ok => setTimeout(ok, t));
const js = async expression => {
  const r = await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
  if (r.exceptionDetails) throw new Error(expression + ': ' + r.exceptionDetails.exception?.description);
  return r.result.value;
};
const open = async (q = '') => { await send('Page.navigate', { url: page + q }); await sleep(400); await js('document.fonts.ready.then(()=>1)'); };
const mouse = (type, x, y, o = {}) => send('Input.dispatchMouseEvent', { type, x, y, button: 'left', buttons: type === 'mouseReleased' ? 0 : 1, clickCount: 1, ...o });
const centre = sel => js(`(()=>{const e=typeof ${JSON.stringify(sel)}==='string'&&document.querySelector(${JSON.stringify(sel)});e.scrollIntoView({block:'nearest'});const r=e.getBoundingClientRect();return[r.x+r.width/2,r.y+r.height/2]})()`);
const click = async (sel, o) => { const [x, y] = await centre(sel); await mouse('mousePressed', x, y, o); await mouse('mouseReleased', x, y, o); };
const dragBy = async (sel, dx, dy, o = {}) => {
  const [x, y] = await centre(sel);
  await mouse('mousePressed', x, y);
  for (let i = 1; i <= 10; i++) await mouse('mouseMoved', x + dx * i / 10, y + dy * i / 10, o);
  const during = await js('({axisT,S:{...S}})');
  await mouse('mouseReleased', x + dx, y + dy);
  await sleep(30);
  return during;
};
const key = async (k, o = {}) => { await send('Input.dispatchKeyEvent', { type: 'keyDown', key: k, code: k, ...o }); await send('Input.dispatchKeyEvent', { type: 'keyUp', key: k, code: k, ...o }); };
const enter = () => key('Enter', { windowsVirtualKeyCode: 13, text: '\r' });
const dial = k => `.dial[data-id="${k}"]`;
const value = k => js('S.' + k);
let failed = 0, count = 0;
const check = (name, ok, detail = '') => { count++; if (!ok) failed++; console.log((ok ? 'ok    ' : 'FAIL  ') + name + (detail === '' ? '' : '  [' + detail + ']')); };
const near = (a, b, e = 1e-3) => Math.abs(a - b) <= e;

try {
  await send('Page.enable'); await send('Runtime.enable'); await send('Network.enable');
  await open();

  if (parts.includes('controls')) {
  const s0 = await js('({...S})');
  check('opens in Tape, already worn', s0.mode === 2 && s0.wear > 40, `wear ${s0.wear}`);
  check('ducking starts at 0, Threshold -18 dB, Release 150 ms', s0.duck === 0 && s0.duck_dry === 0 && s0.duck_threshold === -18 && s0.duck_release === 150);
  const layout = await js(`(()=>{const w=$('window'),bad=[];for(const e of w.querySelectorAll('button,.dial,.name,.value,h2')){if(e.closest('#browser'))continue;const r=e.getBoundingClientRect(),q=w.getBoundingClientRect();if(!r.width||r.left<q.left-.5||r.right>q.right+.5||r.bottom>q.bottom+.5)bad.push(e.textContent||e.className);}return bad})()`);
  check('every control is inside the window, no scrolling, no tabs', layout.length === 0, layout.join('|'));

  // Knobs
  let before = await value('wear');
  await dragBy(dial('wear'), 0, -36);
  check('a 36 px vertical drag moves Wear by 20 %', near(await value('wear'), before + 20, .01), await value('wear'));
  before = await value('wear');
  await dragBy(dial('wear'), 60, 0);
  check('a horizontal drag does nothing', await value('wear') === before);
  await dragBy(dial('wear'), 0, -36, { modifiers: 8 });
  check('Shift makes a fine move', near(await value('wear'), before + 3, .05), await value('wear'));
  await js("$('undo').click()"); await js("$('undo').click()");
  check('one Undo per gesture', await value('wear') === 55, await value('wear'));
  await js("$('redo').click()");
  check('Redo', near(await value('wear'), 75, .01));
  await click(dial('wear')); await click(dial('wear'), { clickCount: 2 });
  check('double-click resets', await value('wear') === 55);
  const typed = async (k, text) => { await click(`:has(>${dial(k)}) .value`); await send('Input.insertText', { text }); await enter(); };
  await typed('mix', '42,5'); check('decimal comma', await value('mix') === 42.5, await value('mix'));
  await typed('time', '0,5 s'); check('0,5 s on Time', await value('time') === 500, await value('time'));
  await typed('time', '1/8.'); check('a note typed on Time', await js('text("time")') === '1/8. \u00B7 375 ms', await js('text("time")'));
  await typed('time', 'hello'); check('nonsense is refused', await js('text("time")') === '1/8. \u00B7 375 ms');
  const undoDepth = await js('C.undo.length'); const [wx, wy] = await centre(dial('drive'));
  for (let i = 0; i < 4; i++) await send('Input.dispatchMouseEvent', { type: 'mouseWheel', x: wx, y: wy, deltaX: 0, deltaY: -10 });
  await sleep(500);
  check('four wheel notches: 2 %, one Undo step', near(await value('drive'), 32) && await js('C.undo.length') === undoDepth + 1, await value('drive'));
  await js(`document.querySelector('${dial('drive')}').focus()`); await key('ArrowUp'); await sleep(450);
  check('arrow key', near(await value('drive'), 32.5));

  await typed('duck_release', '5 s'); check('Release stops at 3 s', await js('text("duck_release")') === '3.00 s', await js('text("duck_release")'));
  await js("$('undo').click()"); check('Release default is still 150 ms', near(await value('duck_release'), 150));

  // Tempo
  const tempo = await js(`(()=>{const o={};S.time_sync=1+NOTES.findIndex(n=>n.n==='1/1');for(const b of [120,60,40,0,NaN,119.99999]){hostBpm=b;o[b]=noteMs(S.time_sync)}hostBpm=400;o.short=noteMs(1);hostBpm=120;S.time_sync=0;S.time=375;render();return o})()`);
  check('1/1: 2 s at 120, halved at 60 and 40, 120 BPM without tempo', tempo[120].v === 2000 && tempo[60].v === 2000 && tempo[60].h === 1 && near(tempo[40].v, 1500) && tempo[0].v === 2000 && tempo['119.99999'].h === 0, JSON.stringify(tempo));
  check('1/64T at 400 BPM is doubled until it reaches 20 ms', near(tempo.short.v, 25) && tempo.short.h === -2, JSON.stringify(tempo.short));
  await click('#echo .pill'); check('Sync takes the nearest note', await js('text("time")') === '1/8. \u00B7 375 ms'); await click('#echo .pill');

  // Graph
  await js('S.time=300;S.feedback=68;render()');
  let axis = await js('axisT'); const x0 = await js('firstX');
  const d = await dragBy('#handle', 90, 6);
  check('first repeat sideways: Time follows the pointer exactly, axis held', d.axisT === axis && near(d.S.time, 300 + 90 / 952 * axis * 1000, 1.5) && d.S.feedback === 68, `${d.S.time.toFixed(1)} ms, x ${x0.toFixed(0)}`);
  const t1 = await value('time');
  await dragBy('#handle', 4, -40);
  check('first repeat upwards: Feedback only', await value('feedback') > 80 && await value('time') === t1, await value('feedback'));
  await js("$('undo').click()"); check('graph drag is one Undo step', await value('feedback') === 68);
  await js("$('handle').focus()"); await key('ArrowRight'); await key('ArrowUp'); await sleep(450);
  check('arrows on the first repeat', await value('time') > t1 && await value('feedback') > 68);

  // Feedback law and self-oscillation
  check('Feedback law inverts', await js('[0,30,80,95,100,102,110,125].every(v=>Math.abs(KN.feedback.m.to(KN.feedback.m.from(v))-v)<1e-9)'));
  const loop = await js(`(()=>{const o=[];for(let m=0;m<5;m++){S=C.s=presetState(2*m);S.wear=100;S.motion_type=0;S.low_cut=20;S.feedback=99.9;const a=model(S);S.feedback=100.1;const b=model(S);o.push([a.endless,b.endless,b.gain])}return o})()`);
  check('99.9 % fades and 100.1 % sustains in the five modes, Wear 100', loop.every(([a, b]) => !a && b), JSON.stringify(loop));
  check('narrow loop filters hold 104 % back, and the window says so', await js(`(()=>{S.feedback=104;S.low_cut=1000;S.high_cut=1000;render();return !M.endless})()`));

  // Modes keep the common values
  await js('load(4)'); const ref = await js('JSON.stringify({...S,mode:0})');
  for (let i = 1; i <= 5; i++) await click(`#modes button:nth-child(${i})`);
  check('five mode changes leave every other value alone', await js('JSON.stringify({...S,mode:0})') === ref && await value('mode') === 4);
  await click('#modes button:nth-child(3)');

  // Motion
  const boxes = () => js(`JSON.stringify([...$('motion').querySelectorAll('.dial,.seg')].map(e=>{const r=e.getBoundingClientRect();return[Math.round(r.x),Math.round(r.y)]}))`);
  const places = new Set(), names = [];
  for (let i = 1; i <= 5; i++) { await click(`#motion [aria-label="Motion effect"] button:nth-child(${i})`); places.add(await boxes()); names.push(await js(`[...$('motion').querySelectorAll('.dial')].map(e=>e.dataset.id).join()`)); }
  check('Motion controls never move', places.size === 1, names.join(' / '));
  await click('#motion [aria-label="Motion effect"] button:nth-child(2)');
  const depth = p => js(`(()=>{S.motion_place=${p};const o={...S,motion_type:0},r=k=>{let d=0;for(let i=0;i<=50;i++)d+=Math.abs(outline(S,k,0,i/50)[0]-outline(o,k,0,i/50)[0])/Math.max(.05,outline(o,k,0,i/50)[0]);return d};return[r(1),r(5)]})()`);
  const inLoop = await depth(0), inPost = await depth(1);
  check('Loop deepens from repeat 1 to 5, Post does not', inLoop[1] > 1.4 * inLoop[0] && inPost[1] < 1.15 * inPost[0], [...inLoop, ...inPost].map(v => v.toFixed(1)).join(' '));
  check('Loop | Post stays visible and usable with Motion off', await js(`(()=>{act(()=>S.motion_type=0);const b=document.querySelector('[aria-label="Motion place"] button:nth-child(2)');b.click();return b.getBoundingClientRect().width>40&&S.motion_place===1})()`));

  // Presets, Mix lock, A/B
  await js('load(4)'); await click('#mixLock'); await js('act(()=>S.mix=77)'); await click('#next');
  check('Mix lock survives a preset change', await value('mix') === 77); await click('#mixLock'); await click('#next');
  check('without the lock the preset sets Mix', await value('mix') === 32, await value('mix'));
  await click('#slotB'); await js('act(()=>S.time=900)'); await click('#slotA'); const a = await value('time'); await click('#slotB');
  check('A and B are independent', a !== 900 && await value('time') === 900); await click('#slotA');
  await click('#presetName'); await click('#browser button:nth-of-type(8)');
  check('preset browser', await value('mode') === 2 && await js("$('browser').hidden"), await js('PRESETS[C.pi].n'));
  for (let i = 0; i < 10; i++) { await click(`[data-preset="${i}"]`); if (await value('mode') !== i >> 1 || await value('duck') !== 0) check('demo recall ' + i, false); }
  check('ten recalls, one click each, ducking left at 0', true);

  }

  // Ducking, simulated: watched in real time
  if (parts.includes('ducking')) {
  let before;
  await js('load(4)'); await click('#duckInput');
  const watch = async t => { let lo = 1, hi = 0, m = 0; for (let i = 0; i < t / 40; i++) { const [f, s] = await js('[sim.fx,sim.shown]'); lo = Math.min(lo, f); hi = Math.max(hi, f); m = Math.max(m, s); await sleep(25); } return { lo, hi, m }; };
  let w = await watch(5200);
  check('Input: down by 20.4 dB while the phrase plays, back to 0 in the gaps', near(20 * Math.log10(w.lo), -20.4, .3) && w.hi === 1, `${(20 * Math.log10(w.lo)).toFixed(1)} dB, max ${w.hi}`);
  await click('#phrase'); await sleep(500); w = await watch(1500);
  check('phrase cut: no reduction', w.lo === 1 && w.m < .5);
  await click('#duckSide'); w = await watch(1500); check('Sidechain: the kick lowers the echo with the phrase cut', w.lo < .12, (20 * Math.log10(w.lo)).toFixed(1) + ' dB');
  await click('#kick'); await sleep(600); await click('#phrase'); w = await watch(4200);
  check('nothing on the side-chain: nothing moves, no fallback to Input', w.lo === 1 && await value('duck_source') === 1);
  check('at 0 the row is dimmed but still works', await js(`(()=>{act(()=>{S.duck=0});return thEl.classList.contains('dim')})()`));
  before = await value('duck_threshold'); await dragBy(dial('duck_threshold'), 0, 18); check('dimmed Threshold can be set', near(await value('duck_threshold'), before - 6, .1), await value('duck_threshold'));

  }

  // Window size
  if (parts.includes('controls'))
  for (const z of [75, 150, 200]) {
    await js(`(()=>{const e=$('zoom');e.value='${z}';e.onchange({target:e});load(4)})()`);
    const h = Math.round(36 * z / 100); await js('scrollTo(0,0)');
    if (z < 200) { await dragBy(dial('drive'), 0, -h); check(`drag range follows the ${z} % window`, near(await value('drive'), 50, .6), await value('drive')); }
  }
  check('nothing from the network', requests.length === 0, requests.join());
  check('no script error', errors.length === 0, errors.join());

  if (parts.includes('captures')) {
    await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 752, deviceScaleFactor: 2, mobile: false });
    const shot = async (name, setup = '') => {
      await open('?bare=1'); await js('sim.on=false;1'); if (setup) await js(setup + ';render();1'); await sleep(250);
      const { data } = await send('Page.captureScreenshot', { format: 'png' });
      writeFileSync(join(root, 'docs/ui', name + '.png'), Buffer.from(data, 'base64'));
    };
    for (const [i, m] of ['clean', 'bucket', 'tape', 'digital', 'diffuse'].entries()) await shot(m, `act(()=>S.mode=${i})`);
    await shot('motion-loop', "act(()=>Object.assign(S,{motion_type:1,phaser_depth:75,feedback:85,wear:25}));hot='motion_place'");
    await shot('motion-post', "act(()=>Object.assign(S,{motion_type:1,phaser_depth:75,feedback:85,wear:25,motion_place:1}));hot='motion_place'");
    await shot('sustain', 'load(3)');
    await shot('ping-pong', 'load(7)');
    // The kick has just hit: simulated time stops there.
    await shot('ducking', 'act(()=>{S.duck=85;S.duck_source=1});sim.t=0;advance(60);frame(last+1);last=1e12');
    console.log('captures written to docs/ui/');
  }
} finally {
  ws.close(); child.kill(); await sleep(300); rmSync(profile, { recursive: true, force: true, maxRetries: 5 });
}
console.log(`${count - failed}/${count} checks passed`);
process.exitCode = failed ? 1 : 0;
