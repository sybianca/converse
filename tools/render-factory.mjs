// SPDX-License-Identifier: AGPL-3.0-only
// node tools/render-factory.mjs [--samples] after a Release build.
// Optional private recordings stay local in the ignored renders directory.
import { execFileSync } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { factoryPage } from './factory-page.mjs';

const out = resolve('build/renders/cnvs-50');
const raw = join(out, 'raw');
const wav = join(out, 'wav');
for (const dir of [raw, wav]) mkdirSync(dir, { recursive: true });
const run = (tool, ...args) =>
    execFileSync(resolve('build/release/tools/converse-' + tool), args.map(String), { encoding: 'utf8' });
run('sources', 'all', raw);
const sources = new Map([
    ['phrase', ['Phrase de synthé', 120]],
    ['snare', ['Caisse claire', 120]],
    ['drums', ['Batterie', 120]],
    ['pad', ['Nappe', 120]],
]);
const scenes = [
    [0, 'phrase', 4, 'Les répétitions restent-elles neutres et bien calées ?'],
    [1, 'snare', 9, 'La spirale monte-t-elle avant de disparaître ?'],
    [2, 'phrase', 4, 'L’écho reste-t-il en retrait sans disparaître ?'],
    [3, 'snare', 7, 'Feedback passe à zéro à 7 s. Le calme revient-il en un passage de 460 ms ?', true],
    [4, 'pad', 5, 'Entre 2 et 6 s, Time passe de 375 à 600 ms puis revient. Entends-tu l’inertie de la bande ?', true],
    [5, 'phrase', 6, 'À la cinquième répétition, le son transformé reste-t-il musical ?'],
    [6, 'drums', 3, 'Les attaques du direct restent-elles lisibles ?'],
    [7, 'drums', 5, 'Distingues-tu le repliement et la chute de hauteur ?'],
    [8, 'pad', 4, 'Peux-tu encore compter les répétitions ?'],
    [8, 'phrase', 4, 'Les réponses restent-elles distinctes sur la phrase ?'],
    [9, 'pad', 9, 'L’octave reste-t-elle agréable en fin de nappe ? Est-ce encore un écho ?'],
];
if (process.argv.includes('--samples')) {
    const list = JSON.parse(readFileSync('samples/listening.json', 'utf8'));
    for (const [kind, index, description] of [
        ['synth', 0, 'Synthé personnel'],
        ['drums', 6, 'Batterie personnelle'],
    ]) {
        const sample = list.find((s) => s.kind === kind);
        if (!sample || !(sample.bpm > 0)) throw new Error('Missing local source or tempo: ' + kind);
        const key = 'local-' + kind;
        execFileSync('afconvert', [
            '-f',
            'WAVE',
            '-d',
            'LEF32@48000',
            join('samples', sample.file),
            join(raw, key + '.wav'),
        ]);
        sources.set(key, [description, sample.bpm]);
        scenes.push([index, key, 3, 'Le calage suit-il le tempo d’origine de ton extrait ?']);
    }
}

const input = (key) => join(raw, 'source-' + key + '.wav');
for (const key of sources.keys()) run('match', '--target', -20, '--ceiling', -3, join(raw, key + '.wav'), input(key));

const pairs = [];
const rows = scenes.map(([index, key, tail, question, gesture], i) => {
    const [source, bpm] = sources.get(key);
    const id = String(i + 1).padStart(2, '0');
    const original = join(raw, id + '-direct.wav');
    const processed = join(raw, id + '-preset.wav');
    run('render', input(key), original, 'mix=0', 'stereo=Straight', '--tail', tail);
    const stats = JSON.parse(
        run('factory-render', index, input(key), bpm, processed, tail, ...(gesture ? ['gesture'] : [])),
    );
    if (!Number.isFinite(stats.outputLufs) || !(stats.peak > 0 && stats.peak <= 1))
        throw new Error('Invalid render ' + stats.name);
    const paths = {};
    for (const [side, file] of [
        ['dry', original],
        ['wet', processed],
    ]) {
        const name = id + '-' + side + '.wav';
        paths[side] = 'wav/' + name;
        pairs.push([file, join(raw, 'matched-' + name), join(wav, name)]);
    }
    return {
        index,
        name: stats.name,
        source,
        bpm,
        question,
        ...paths,
        inputLufs: stats.inputLufs.toFixed(2),
        outputLufs: stats.outputLufs.toFixed(2),
        peakDb: (20 * Math.log10(stats.peak)).toFixed(2),
    };
});
const log = run('match', '--target', -20, '--ceiling', -1, ...pairs.flatMap(([a, b]) => [a, b]));
for (const [, matched, dest] of pairs) run('render', matched, dest, 'mix=0', '--format', 'pcm16');
writeFileSync(join(out, 'levels.txt'), log);
writeFileSync(join(out, 'scenes.json'), JSON.stringify(rows, null, 2) + '\n');
writeFileSync(join(out, 'index.html'), factoryPage(rows));
console.log(rows.length + ' comparisons in ' + join(out, 'index.html'));
