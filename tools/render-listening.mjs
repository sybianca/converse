// SPDX-License-Identifier: AGPL-3.0-only
// Renders the listening set of CNVS-11 at matched loudness, with its blind page.
//     node tools/render-listening.mjs [build directory] [output directory]
import { execFile } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { promisify } from 'node:util';

const run = promisify(execFile);
const build = resolve(process.argv[2] ?? 'build/release', 'tools');
const out = resolve(process.argv[3] ?? 'build/renders/cnvs-11');
const exe = (name) => join(build, name + (process.platform === 'win32' ? '.exe' : ''));
const kTargetLufs = '-20', kCeilingDbfs = '-1';

const kNeutral = ['mode=Clean', 'drive=0', 'wear=0', 'wobble=0'];
const groups = [
    {
        source: 'phrase', tail: 5, base: ['time=375', 'feedback=68', 'mix=50'],
        title: 'Phrase : l’usure de Clean',
        question: 'Les répétitions restent-elles le témoin neutre des futurs modes ? À partir de quel extrait l’usure devient-elle un caractère ?',
        items: [
            ['neutral', 'Neutre : Drive, Wear et Wobble à 0', []],
            ['plain-reply', 'Plain reply, réglage de SPEC : 1/8 pointée, Feedback 45, Mix 30, Wear 12', ['time_sync=1/8.', 'feedback=45', 'mix=30', 'wear=12']],
            ['wear-55', 'Wear 55', ['wear=55']],
            ['drive-60', 'Drive 60', ['drive=60']],
            ['wear-100-drive-60', 'Wear 100 et Drive 60', ['wear=100', 'drive=60']],
        ],
    },
    {
        source: 'snare', tail: 14, base: ['time=250', 'mix=50'],
        title: 'Caisse claire : l’emballement, puis le calme',
        question: 'L’approche des 100 % est-elle jouable ? Quand Feedback revient à 0, après 9 s dans certains extraits, le calme revient-il assez vite et sans défaut ?',
        items: [
            ['feedback-90', 'Feedback 90', ['feedback=90']],
            ['feedback-97', 'Feedback 97', ['feedback=97']],
            ['feedback-104-then-0', 'Feedback 104, puis 0 à 9 s', ['feedback=104', '--at', '9', 'feedback=0']],
            ['feedback-110-then-0', 'Feedback 110, puis 0 à 9 s', ['feedback=110', '--at', '9', 'feedback=0']],
            ['feedback-110-worn-then-0', 'Feedback 110, Drive 45, Wear 60, puis 0 à 9 s', ['feedback=110', 'drive=45', 'wear=60', '--at', '9', 'feedback=0']],
        ],
    },
    {
        source: 'drums', tail: 3, base: ['time_sync=1/8', 'feedback=52', 'mix=32'],
        title: 'Batterie : la lisibilité des attaques',
        question: 'Les attaques du direct restent-elles lisibles dans chaque extrait ?',
        items: [
            ['neutral', 'Neutre', []],
            ['low-cut-180', 'Low cut 180 Hz, Drive 15, Wear 35', ['low_cut=180', 'drive=15', 'wear=35']],
            ['wear-100', 'Wear 100', ['wear=100']],
            ['drive-100', 'Drive 100', ['drive=100']],
        ],
    },
    {
        source: 'pad', tail: 5, base: ['time=375', 'feedback=68', 'mix=50'],
        title: 'Nappe : la dérive et le mouvement de Time',
        question: 'La dérive est-elle lente et légère, ou gênante ? Un des extraits change de Time à 4 s puis à 6 s : entends-tu un cran, un clic, un trou ?',
        items: [
            ['neutral', 'Neutre', []],
            ['wobble-35', 'Wobble 35', ['wobble=35']],
            ['wobble-100', 'Wobble 100', ['wobble=100']],
            ['time-moves', 'Time de 375 à 250 ms à 4 s, puis 500 ms à 6 s', ['--at', '4', 'time=250', '--at', '6', 'time=500']],
        ],
    },
];

mkdirSync(join(out, 'raw'), { recursive: true });
await run(exe('converse-sources'), ['all', join(out, 'raw')]);

const reports = await Promise.all(groups.map(async (group) => {
    const names = group.items.map(([name]) => `${group.source}-${name}.wav`);
    await Promise.all(group.items.map(([, , settings], i) =>
        run(exe('converse-render'), [join(out, 'raw', `${group.source}.wav`), join(out, 'raw', names[i]),
            ...kNeutral, ...group.base, ...settings, '--tempo', '120', '--tail', String(group.tail)])));
    // The dry source belongs to the group: it is the open reference, at the same loudness.
    const files = [`${group.source}.wav`, ...names];
    const { stdout } = await run(exe('converse-match'), ['--target', kTargetLufs, '--ceiling', kCeilingDbfs,
        ...files.flatMap((f) => [join(out, 'raw', f), join(out, f === `${group.source}.wav` ? `${group.source}-dry.wav` : f)])]);
    return stdout.replaceAll(join(out, '/'), '');
}));

writeFileSync(join(out, 'manifest.json'), JSON.stringify({
    title: 'Converse · CNVS-11, la boucle Clean',
    intro: 'Quatre groupes, à écouter dans l’ordre. La référence est la source sans écho.',
    groups: groups.map((g) => ({
        title: g.title, question: g.question, reference: `${g.source}-dry.wav`,
        items: g.items.map(([name, label]) => ({ label, file: `${g.source}-${name}.wav` })),
    })),
}, null, 2));
await run(process.execPath, ['tools/listening-page.mjs', join(out, 'manifest.json'), join(out, 'index.html')]);
console.log(reports.join('\n'));
