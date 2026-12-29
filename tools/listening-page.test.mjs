// SPDX-License-Identifier: AGPL-3.0-only
// node --test tools/listening-page.test.mjs
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { webcrypto } from 'node:crypto';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { after, test } from 'node:test';
import { fileURLToPath } from 'node:url';
import vm from 'node:vm';

import { buildPage, escapeHtml, validateManifest } from './listening-page.mjs';

const dir = mkdtempSync(join(tmpdir(), 'converse-page-'));
after(() => rmSync(dir, { recursive: true, force: true }));
mkdirSync(join(dir, 'wav'));
const kFiles = ['wav/dry ref.wav', 'wav/zebra#1.wav', 'wav/yak?2.wav', 'wav/xerus%3.wav'];
for (const file of kFiles) writeFileSync(join(dir, file), '');

const manifest = {
    title: 'Essai <b>&',
    intro: 'Intro "citée" <script>alert(1)</script>',
    groups: [{
        title: 'Phrase </h2>',
        question: 'Lequel <img src=x> ?',
        reference: kFiles[0],
        items: [
            { label: 'Cubique secrète', file: kFiles[1] },
            { label: 'Ordre </script> élevé', file: kFiles[2] },
            { label: 'Linéaire cachée', file: kFiles[3] },
        ],
    }, {
        title: 'Nappe',
        question: 'Et là ?',
        items: [{ label: 'Version unique', file: kFiles[1] }],
    }],
};
const kSecrets = manifest.groups.flatMap((g) => g.items.flatMap((i) => [i.label, i.file.slice(4, -4)]));
const page = buildPage(manifest);

const decodeData = (html) =>
    JSON.parse(Buffer.from(html.match(/id="data">([^<]*)</)[1], 'base64').toString('utf8'));

test('manifest text is escaped', () => {
    assert.equal(escapeHtml(`<a href="x">&'`), '&#60;a href=&#34;x&#34;&#62;&#38;&#39;');
    for (const raw of ['<b>', '<script>alert', '<img src=x>', '"citée"'])
        assert.ok(!page.includes(raw), raw);
    assert.ok(page.includes(escapeHtml('Phrase </h2>')));
    assert.equal(page.match(/<\/script>/g).length, 2); // only the page's own two
});

test('labels and file names are not readable in the page before reveal', () => {
    for (const secret of kSecrets) assert.ok(!page.includes(secret), secret);
    assert.ok(!page.includes('.wav"'));
    assert.ok(!/<audio/i.test(page));
});

test('every file is present, as a relative URL', () => {
    const data = decodeData(page);
    const sources = data.groups.flatMap((g) => [g.reference, ...g.items.map((i) => i.src)]).filter(Boolean);
    assert.deepEqual(sources.map(decodeURIComponent), [...kFiles, kFiles[1]]);
    for (const source of sources) assert.ok(!/[#? ]/.test(source), source);
});

test('the page is self-contained and offline', () => {
    assert.ok(!/fetch\(|XMLHttpRequest|AudioContext|<link|https?:\/\//.test(page));
    assert.ok(page.includes('égalisés en LUFS'));
    assert.ok(page.includes('n’affirme rien sur le son'));
});

test('the page only claims matched levels when they are', () => {
    assert.ok(!buildPage({ ...manifest, matched: false }).includes('égalisés en LUFS'));
    assert.ok(buildPage({ ...manifest, matched: true }).includes('égalisés en LUFS'));
});

test('validation errors are readable', () => {
    assert.deepEqual(validateManifest(manifest, dir), []);
    assert.match(validateManifest([], dir)[0], /expected a JSON object/);
    assert.match(validateManifest({ title: 'x', groups: [] }, dir)[0], /groups: expected a non-empty array/);
    const errors = validateManifest({
        groups: [{
            title: 't',
            refrence: 'a.wav',
            reference: 'wav/missing.wav',
            items: [{ file: '/etc/hosts' }, { label: 'x', file: 'https://example.org/a.wav' }, 3],
        }, { title: 't', question: 'q', items: [] }],
    }, dir).join('\n');
    for (const expected of [/title: expected a non-empty string/, /unknown key "refrence"/,
        /groups\[0\]\.question/, /reference: file not found: .*missing\.wav/, /items\[0\]\.label/,
        /items\[0\]\.file: .*relative/, /items\[1\]\.file: .*relative/, /items\[2\]: expected an object/,
        /groups\[1\]\.items: expected 1 to 26/])
        assert.match(errors, expected);
});

test('the command line writes the page, or fails with a message and no page', () => {
    const script = fileURLToPath(new URL('listening-page.mjs', import.meta.url));
    const run = (...args) => spawnSync(process.execPath, [script, ...args], { encoding: 'utf8' });
    writeFileSync(join(dir, 'ok.json'), JSON.stringify(manifest));
    assert.equal(run(join(dir, 'ok.json'), join(dir, 'ok.html')).status, 0);
    assert.equal(readFileSync(join(dir, 'ok.html'), 'utf8'), page);

    const bad = structuredClone(manifest);
    bad.groups[0].items[0].file = 'wav/gone.wav';
    writeFileSync(join(dir, 'bad.json'), JSON.stringify(bad));
    const result = run(join(dir, 'bad.json'), join(dir, 'bad.html'));
    assert.equal(result.status, 1);
    assert.match(result.stderr, /file not found/);
    assert.ok(!existsSync(join(dir, 'bad.html')));
    assert.equal(run().status, 1);
});

// Just enough of a DOM to run the page's script.
class Element {
    constructor(tag) {
        Object.assign(this, { tagName: tag.toUpperCase(), children: [], attributes: {}, listeners: {},
            textContent: '', value: '', hidden: false, type: '' });
    }
    append(...nodes) { this.children.push(...nodes); }
    setAttribute(name, value) { this.attributes[name] = value; }
    getAttribute(name) { return this.attributes[name] ?? null; }
    addEventListener(type, handler) { (this.listeners[type] ??= []).push(handler); }
    fire(type, event = {}) { for (const handler of this.listeners[type] ?? []) handler(event); }
    focus() {}
    select() {}
}

function load(html, clipboard) {
    const byId = {};
    for (const [, tag, id] of html.matchAll(/<(\w+)[^>]*?\sid="([\w-]+)"/g)) byId[id] = new Element(tag);
    byId.data.textContent = html.match(/id="data">([^<]*)</)[1];
    byId.loop.checked = true;
    const audios = [];
    class Audio extends Element {
        constructor() {
            super('audio');
            Object.assign(this, { paused: true, ended: false, currentTime: 0, duration: 8 });
            audios.push(this);
        }
        play() { this.paused = false; this.fire('play'); return Promise.resolve(); }
        pause() { this.paused = true; }
    }
    const document = new Element('document');
    document.getElementById = (id) => byId[id];
    document.createElement = (tag) => new Element(tag);
    document.execCommand = () => false;
    const code = html.match(/<script>\n([\s\S]*)<\/script>/)[1];
    vm.runInNewContext(code, { document, Audio, atob, TextDecoder, crypto: webcrypto, navigator: { clipboard },
        localStorage: { getItem: () => { throw new Error('refused'); }, setItem: () => { throw new Error('refused'); } } });

    const all = () => {
        const out = [];
        const walk = (e) => { out.push(e); e.children.forEach(walk); };
        Object.values(byId).filter((e) => e !== byId.data).forEach(walk);
        return out;
    };
    const visible = () => all().flatMap((e) => [e.textContent, e.value, ...Object.values(e.attributes)]).join('\n');
    const key = (k, target = new Element('body')) => {
        let prevented = false;
        document.fire('keydown', { key: k, target, preventDefault: () => { prevented = true; } });
        return prevented;
    };
    const playing = () => audios.filter((a) => !a.paused);
    return { byId, audios, all, visible, key, playing };
}

test('script: blind until reveal, one excerpt at a time, position kept', () => {
    const app = load(page);
    for (const secret of kSecrets) assert.ok(!app.visible().includes(secret), secret);
    assert.equal(app.audios.length, 5);

    assert.ok(app.key(' '));
    assert.equal(app.playing().length, 1);
    const first = app.playing()[0];
    assert.equal(first.src, 'wav/dry%20ref.wav'); // the reference comes first
    first.currentTime = 3.5;
    app.key('b');
    assert.equal(app.playing().length, 1);
    assert.notEqual(app.playing()[0], first);
    assert.equal(app.playing()[0].currentTime, 3.5);
    app.key('0');
    assert.equal(app.playing()[0], first);

    // Another group takes over; typing in a note does not drive the player.
    const sections = app.byId['group-1'];
    sections.fire('pointerdown');
    app.key(' ');
    assert.equal(app.playing().length, 1);
    assert.equal(app.playing()[0].src, 'wav/zebra%231.wav');
    assert.ok(!app.key(' ', new Element('textarea')));
    assert.equal(app.playing().length, 1);

    app.audios[1].fire('error');
    for (const secret of kSecrets) assert.ok(!app.visible().includes(secret), secret);
    assert.match(app.visible(), /Impossible de charger : Extrait [ABC]/);

    for (const button of app.all().filter((e) => e.textContent === 'Révéler')) button.fire('click');
    for (const item of manifest.groups.flatMap((g) => g.items))
        assert.ok(app.visible().includes(`${item.label} (${item.file})`), item.label);
});

test('script: copied notes carry the real labels; the text stays hidden before reveal', async () => {
    let copied = '';
    const app = load(page, { writeText: (text) => { copied = text; return Promise.resolve(); } });
    app.byId.copy.fire('click');
    await null;
    for (const item of manifest.groups.flatMap((g) => g.items)) assert.ok(copied.includes(item.label));

    const refused = load(page, { writeText: () => Promise.reject(new Error('refused')) });
    refused.byId.copy.fire('click');
    await new Promise((done) => setImmediate(done));
    for (const secret of kSecrets) assert.ok(!refused.visible().includes(secret), secret);
    assert.equal(refused.byId['copy-show'].hidden, false);
    refused.byId['copy-show'].fire('click');
    assert.ok(refused.byId['copy-fallback'].value.includes('Cubique secrète'));
});

test('script: excerpts are shuffled', () => {
    const orders = new Set();
    for (let i = 0; i < 60; ++i) {
        const app = load(page);
        orders.add(app.audios.slice(1, 4).map((a) => a.src).join());
    }
    assert.equal(orders.size, 6);
});
