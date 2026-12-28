// SPDX-License-Identifier: AGPL-3.0-only
// The runaway, played on sounds of your own: the previous engine up to 110 % against this one up to 125 %, blind.
//     CONVERSE_BEFORE=<tools directory of commit 6b1854d> node tools/render-samples.mjs [output directory]
// Reads samples/listening.json (never committed): [{ "file": "loop.wav", "kind": "drums", "bpm": 120 }, ...].
// macOS only: afconvert reads any format.
import { execFile } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { promisify } from 'node:util';

const run = promisify(execFile);
const kRate = 48000, kPeak = 0.7; // -3 dBFS
const out = resolve(process.argv[2] ?? 'build/renders/cnvs-15-wild');
const before = process.env.CONVERSE_BEFORE;
if (!before) {
    console.error('set CONVERSE_BEFORE to the tools directory of a build of commit 6b1854d');
    process.exit(1);
}
const list = JSON.parse(readFileSync('samples/listening.json', 'utf8'));
mkdirSync(join(out, 'raw'), { recursive: true });

// Channels of a 32-bit float WAV.
function readWav(path) {
    const b = readFileSync(path);
    let channels = 0;
    for (let p = 12; p + 8 <= b.length;) {
        const id = b.toString('latin1', p, p + 4), size = b.readUInt32LE(p + 4);
        if (id === 'fmt ') channels = b.readUInt16LE(p + 10);
        if (id === 'data') {
            const frames = Math.floor(Math.min(size, b.length - p - 8) / 4 / channels);
            return Array.from({ length: channels }, (_, c) => Float32Array.from({ length: frames }, (_, i) => b.readFloatLE(p + 8 + 4 * (i * channels + c))));
        }
        p += 8 + size + (size & 1);
    }
    throw new Error(`${path}: no audio`);
}

function writeWav(path, [left, right]) {
    const b = Buffer.alloc(44 + left.length * 8);
    b.write('RIFF', 0, 'latin1'); b.writeUInt32LE(b.length - 8, 4); b.write('WAVEfmt ', 8, 'latin1');
    b.writeUInt32LE(16, 16); b.writeUInt16LE(3, 20); b.writeUInt16LE(2, 22); b.writeUInt32LE(kRate, 24);
    b.writeUInt32LE(kRate * 8, 28); b.writeUInt16LE(8, 32); b.writeUInt16LE(32, 34);
    b.write('data', 36, 'latin1'); b.writeUInt32LE(left.length * 8, 40);
    for (let i = 0; i < left.length; ++i) { b.writeFloatLE(left[i], 44 + 8 * i); b.writeFloatLE(right[i], 48 + 8 * i); }
    writeFileSync(path, b);
}
const peakOf = (channels) => channels.reduce((m, c) => c.reduce((n, x) => Math.max(n, Math.abs(x)), m), 0);

const loaded = await Promise.all(list.map(async (s, i) => {
    const path = join(out, 'raw', `source-${i}.wav`);
    await run('afconvert', ['-f', 'WAVE', '-d', `LEF32@${kRate}`, join('samples', s.file), path]);
    const [left, right = left] = readWav(path);
    return { ...s, channels: [left, right] };
}));
const taken = {};
// Turns through the samples of a kind, so that a new file enters the rotation by itself.
function pick(kinds) {
    for (const kind of kinds) {
        const all = loaded.filter((s) => s.kind === kind);
        if (all.length > 0) return all[(taken[kind] = (taken[kind] ?? -1) + 1) % all.length];
    }
    return undefined;
}

// The sound for `seconds`. A loop starts again on a whole number of beats; a hit comes back every four beats.
// `bpm`: played at another speed, pitch included, to sit with another loop.
function lay(sample, seconds, bpm = sample.bpm) {
    const speed = bpm / sample.bpm, beat = 60 * kRate / bpm, length = sample.channels[0].length / speed;
    const period = sample.kind === 'hit' ? 4 * beat : Math.max(1, Math.round(length / beat)) * beat;
    const level = 0.5 / peakOf(sample.channels);
    return sample.channels.map((c) => Float32Array.from({ length: Math.round(seconds * kRate) }, (_, n) => {
        const at = (n % period) * speed, i = Math.floor(at), a = c[i] ?? 0, b = c[i + 1] ?? 0;
        return level * (a + (at - i) * (b - a));
    }));
}

// Feedback as the hand turns it: the same travel of the knob on both engines, whose laws part after 102 %.
const law = (travel, most) => (travel <= 0.5 ? 160 * travel : travel <= 0.9 ? 80 + (travel - 0.5) * 55 : 102 + (travel - 0.9) * 10 * (most - 102));
function played(points, most) {
    const steps = [];
    points.forEach(([t, travel], k) => {
        const [t0, from] = points[k - 1] ?? [t, travel];
        const count = Math.max(1, Math.round((t - t0) * 50));
        for (let i = 1; i <= count; ++i)
            steps.push('--at', (t0 + (t - t0) * i / count).toFixed(3), `feedback=${law(from + (travel - from) * i / count, most).toFixed(3)}`);
    });
    return steps;
}
// Pushed, held, brought back, pushed once more, cut.
const kPlayed = [[2.5, 0.45], [4, 1], [8, 1], [8.3, 0.4], [9.8, 0.4], [10.3, 1], [13, 1], [13.02, 0]];
const kHeld = [[1, 0.5], [2, 1], [12, 1], [12.02, 0]];
const kSeconds = 12, kTail = 4;

const scenes = [
    { name: 'tape-drums', kinds: ['drums'], title: 'Tape sur batterie, Feedback joué', settings: ['mode=Tape', 'time_sync=1/8.'] },
    { name: 'digital-drums', kinds: ['drums'], title: 'Digital sur batterie, Feedback joué', settings: ['mode=Digital', 'time_sync=1/8'] },
    { name: 'bucket-bass', kinds: ['bass', 'synth'], title: 'Bucket sur basse, Feedback joué', settings: ['mode=Bucket', 'time_sync=1/8.'] },
    { name: 'clean-vocal', kinds: ['vocal', 'synth'], title: 'Clean sur voix, Feedback joué', settings: ['mode=Clean', 'time_sync=1/4'] },
    { name: 'tape-hit', kinds: ['hit', 'hats'], title: 'Tape sur un coup isolé, Feedback au maximum pendant 10 s', settings: ['mode=Tape', 'time_sync=1/8.'], points: kHeld, once: true },
    { name: 'digital-hats', kinds: ['hats', 'hit'], title: 'Digital sur charleys, Feedback au maximum pendant 10 s', settings: ['mode=Digital', 'time_sync=1/8.'], points: kHeld },
    { name: 'pitch-vocal', kinds: ['vocal', 'synth'], title: 'Clean avec Pitch −12 dans la boucle, sur voix', settings: ['mode=Clean', 'time_sync=1/8.', 'drive=0', 'wear=0', 'motion_type=Pitch', 'pitch_semi=-12'], points: kHeld,
        question: 'Pitch −12 tombait dans un grave inaudible. Le grave de la nouvelle version est-il un son utile, ou une bosse gênante ?' },
    { name: 'tape-synth', kinds: ['synth'], title: 'Tape sur synthé, Feedback joué', settings: ['mode=Tape', 'time_sync=1/8.'] },
    { name: 'diffuse-synth', kinds: ['synth'], title: 'Diffuse sur synthé, Feedback joué', settings: ['mode=Diffuse', 'time_sync=1/4'] },
    { name: 'digital-synth', kinds: ['synth'], title: 'Digital sur synthé, Feedback joué', settings: ['mode=Digital', 'time_sync=1/8.'] },
    { name: 'diffuse-mix', kinds: ['drums'], with: ['bass'], title: 'Petit mix : batterie dans Diffuse, basse sans écho', settings: ['mode=Diffuse', 'time_sync=1/8.'],
        question: 'Tu doutais de Diffuse dans un mix. La basse et la batterie restent-elles lisibles quand l’écho s’emballe ?' },
];

const groups = await Promise.all(scenes.map((scene) => ({ ...scene, sample: pick(scene.kinds), beside: scene.with && pick(scene.with) }))
    .filter((s) => s.sample && (!s.with || s.beside)).map(async (s) => {
        const bpm = s.beside?.bpm ?? s.sample.bpm;
        const source = lay(s.sample, s.once ? Math.min(kSeconds, 240 / bpm) : kSeconds, bpm);
        const file = (what) => `${s.name}-${what}.wav`, raw = (what) => join(out, 'raw', file(what));
        writeWav(raw('dry'), source);
        const tail = kTail + kSeconds - source[0].length / kRate;
        const versions = [['before', before, 110], ['after', resolve('build/release/tools'), 125]];
        await Promise.all(versions.map(([what, tools, most]) => run(join(resolve(tools), 'converse-render'),
            [raw('dry'), raw(what), 'mix=45', ...s.settings, 'feedback=70', '--tempo', String(bpm), '--tail', tail.toFixed(3), ...played(s.points ?? kPlayed, most)])));
        const beside = s.beside && lay(s.beside, kSeconds + kTail, bpm);
        const rendered = ['dry', 'before', 'after'].map((what) => [what, readWav(raw(what)).map((c, k) => (beside ? c.map((x, n) => x + 0.7 * beside[k][n]) : c))]);
        // One gain for the three: matched one by one, the rise that is judged here would be taken away.
        const gain = kPeak / Math.max(...rendered.map(([, c]) => peakOf(c)));
        for (const [what, c] of rendered) writeWav(join(out, file(what)), c.map((x) => x.map((v) => v * gain)));
        return {
            title: s.title, question: s.question ?? 'Lequel s’emballe comme tu l’attends ? Lequel est le plus jouable ? Note ce qui manque ou ce qui va trop loin.',
            reference: file('dry'),
            items: [{ label: 'Actuel : jusqu’à 110 %', file: file('before') }, { label: 'Essai : jusqu’à 125 %', file: file('after') }],
        };
    }));

writeFileSync(join(out, 'manifest.json'), JSON.stringify({
    title: 'Converse · CNVS-15, l’emballement joué sur tes sons',
    intro: 'Des paires à l’aveugle, avec le même geste sur Feedback. Baisse le volume avant de commencer : certains extraits montent très fort. Dans une paire, le direct a le même niveau des deux côtés ; seul l’écho diffère, y compris en niveau.',
    groups,
}, null, 2));
await run(process.execPath, ['tools/listening-page.mjs', join(out, 'manifest.json'), join(out, 'index.html')]);
console.log(`${groups.length} pairs in ${out}`);
