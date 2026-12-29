// SPDX-License-Identifier: AGPL-3.0-only
// Blind listening on sounds of your own.
//     node tools/render-samples.mjs [set] [output directory]
// Sets: "transitions" (the latest), "dialogue", "stereo", "wild" and "digital". "transitions", "wild" and "digital" compare with an
// older build, whose tools directory goes in CONVERSE_BEFORE: commit b004b30 for "transitions", 6b1854d for "wild", 5bbb8a4 for "digital".
// Reads samples/listening.json (never committed): [{ "file": "loop.wav", "kind": "drums", "bpm": 120 }, ...].
// macOS only: afconvert reads any format.
import { execFile } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { promisify } from 'node:util';

const run = promisify(execFile);
const kRate = 48000, kPeak = 0.7; // -3 dBFS
const setName = process.argv[2] ?? 'transitions';
const out = resolve(process.argv[3] ?? join('build/renders', `${{ transitions: 'cnvs-22', dialogue: 'cnvs-21', stereo: 'cnvs-20' }[setName] ?? 'cnvs-15'}-${setName}`));
const before = process.env.CONVERSE_BEFORE;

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

// Everything the page needs is declared below, in `sets`; the samples are only read once the set is known to be there.
const list = JSON.parse(readFileSync('samples/listening.json', 'utf8'));
mkdirSync(join(out, 'raw'), { recursive: true });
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

// A phrase at any tempo, at the pitch of the sample: four eighths cut from it, all as loud, each followed by an eighth of silence,
// then four empty beats for the echo to answer.
const kPhraseSeconds = 12, kCutFade = 0.005 * kRate, kHeard = 0.2; // a cut starts where the sound passes a fifth of its peak
function phrase(sample, bpm) {
    const beat = 60 * kRate / bpm, note = Math.round(beat / 2), cycle = Math.round(8 * beat);
    const [left, right] = sample.channels, peak = peakOf(sample.channels), length = left.length, gains = [];
    const starts = [];
    for (let n = 0; n < length && starts.length < 4; ++n)
        if (Math.max(Math.abs(left[n]), Math.abs(right[n])) > kHeard * peak && n + note <= length) {
            starts.push(n);
            gains.push(0.5 / peakOf(sample.channels.map((c) => c.subarray(n, n + note))));
            n += note;
        }
    if (starts.length === 0) throw new Error('a sample is too short for its phrase');
    const cycles = Math.max(2, Math.ceil(kPhraseSeconds * kRate / cycle));
    const out = sample.channels.map(() => new Float32Array(cycles * cycle));
    for (let k = 0; k < 4 * cycles; ++k) {
        const cut = k % 4 % starts.length, from = starts[cut], to = Math.floor(k / 4) * cycle + Math.round((k % 4) * beat);
        for (let n = 0; n < note; ++n)
            out.forEach((c, ch) => { c[to + n] = gains[cut] * Math.min(1, n / kCutFade, (note - n) / kCutFade) * sample.channels[ch][from + n]; });
    }
    return out;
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

const wild = [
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

const kPair = [['before', 'Actuel : jusqu’à 110 %', { old: true, most: 110 }], ['after', 'Essai : jusqu’à 125 %', {}]];
const kDigitalPair = [['before', 'Digital actuel', { old: true }], ['after', 'Essai : annulation réduite', {}]];
const digital = (name, kinds, title, sync, points, question) => ({ name, kinds, title, settings: ['mode=Digital', `time_sync=${sync}`], points, items: kDigitalPair, matched: points === kSteady,
    question: question ?? (points === kSteady ? 'Lequel préfères-tu en usage courant ? L’un des deux est-il plus sourd ?' : 'Lequel s’emballe comme tu l’attends ?') });
const kSteady = [[12, 0.42], [12.02, 0]]; // Feedback 67
const modes = ['Clean', 'Bucket', 'Tape', 'Digital', 'Diffuse'].map((mode) => [mode.toLowerCase(), mode, { settings: [`mode=${mode}`] }]);

// CNVS-20. The delays of Wide are told apart by nothing but their label, revealed at the end.
const kDelays = [6, 11, 18, 25];
const wides = kDelays.map((ms) => [`wide-${ms}`, `Wide, voie droite à ${ms} ms`, { settings: ['stereo=Wide', '--wide-delay', String(ms)] }]);
const straight = ['straight', 'Straight', { settings: ['stereo=Straight'] }];
const kDelayQuestion = 'Quel extrait est le plus large sans que tu entendes deux attaques ? L’écho penche-t-il d’un côté dans l’un d’eux ?';
const kMonoQuestion = 'Ici tout est en mono, et le niveau de l’écho n’est PAS compensé : c’est lui que tu juges. L’écho recule-t-il trop dans certains extraits ? Sonne-t-il creux ? Lesquels refuserais-tu ?';
const stereo = [
    { name: 'delay-drums', kinds: ['drums'], title: '1. Décalage de Wide, batterie dans Tape', settings: ['mode=Tape', 'time_sync=1/8.'], question: kDelayQuestion, items: wides },
    { name: 'delay-vocal', kinds: ['vocal'], title: '2. Décalage de Wide, voix dans Diffuse', settings: ['mode=Diffuse', 'time_sync=1/4'], question: kDelayQuestion, items: wides },
    { name: 'delay-synth', kinds: ['synth'], title: '3. Décalage de Wide, synthé dans Tape', settings: ['mode=Tape', 'time_sync=1/8.'], question: kDelayQuestion, items: wides },
    { name: 'mono-drums', kinds: ['drums'], title: '4. En mono : batterie dans Tape', settings: ['mode=Tape', 'time_sync=1/8.'], question: kMonoQuestion, items: [straight, ...wides], mono: true, matched: false },
    { name: 'mono-synth', kinds: ['synth'], title: '5. En mono : synthé dans Digital', settings: ['mode=Digital', 'time_sync=1/8.'], question: kMonoQuestion, items: [straight, ...wides], mono: true, matched: false },
    { name: 'three', kinds: ['synth'], title: '6. Les trois réglages de Stereo, synthé dans Bucket', settings: ['mode=Bucket', 'time_sync=1/8.'],
        items: [straight, ['wide', 'Wide, 11 ms', { settings: ['stereo=Wide'] }], ['ping-pong', 'Ping-pong', { settings: ['stereo=Ping-pong'] }]],
        question: 'Reconnais-tu les trois ? Lequel garderais-tu dans un morceau ? Ping-pong est-il trop fort d’un côté ?' },
    { name: 'width', kinds: ['vocal'], title: '7. Width sur Wide, voix dans Clean', settings: ['mode=Clean', 'time_sync=1/8.', 'stereo=Wide'],
        items: [0, 100, 200].map((w) => [`width-${w}`, `Width ${w} %`, { settings: [`width=${w}`] }]),
        question: 'Le plus large reste-t-il utilisable, ou l’écho se vide-t-il au centre ?' },
    { name: 'phaser', kinds: ['synth', 'chords'], title: '8. Phaser dans la boucle : les deux voies ensemble, ou en sens opposé', settings: ['mode=Clean', 'time_sync=1/8.', 'motion_type=Phaser'],
        items: [straight, ['wide', 'Wide, 11 ms, balayage opposé', { settings: ['stereo=Wide'] }]],
        question: 'Le mouvement opposé apporte-t-il de l’espace, ou un malaise au casque ?' },
].map((scene) => ({ matched: true, ...scene, points: kSteady }));

const kDialogue = [150, 1000, 3000].map((ms) => [`release-${ms}`, `Release ${ms} ms`, { settings: ['duck=100', `duck_release=${ms}`] }]);
const dialogue = [
    [120, 'synth', 'synthé', 'Tape'], [90, 'vocal', 'voix', 'Diffuse'], [60, 'synth', 'synthé', 'Bucket'], [40, 'vocal', 'voix', 'Tape'],
].map(([bpm, kind, name, mode], i) => ({
    name: `dialogue-${bpm}`, kinds: [kind], bpm, title: `${i + 1}. ${name[0].toUpperCase()}${name.slice(1)} à ${bpm} BPM, dans ${mode}`,
    settings: [`mode=${mode}`, 'time_sync=1/8.', 'mix=50'], points: [[0, 0.42]], items: kDialogue, reference: ['none', 'Sans ducking', {}],
    question: 'Quel extrait donne le meilleur dialogue : l’écho s’efface pendant les notes, puis répond dans le silence ? Y en a-t-il un où il pompe entre les notes, ou revient trop tard ?',
}));

// CNVS-22. The same moves on both engines, on the beat. `every`: beats between two moves.
const turns = (every, ...values) => (beat) => {
    const steps = [];
    for (let k = 0; (k + 1) * every * beat < kSeconds + 1; ++k) steps.push('--at', ((k + 1) * every * beat).toFixed(3), values[k % values.length]);
    return steps;
};
const kMovePair = [['before', 'Avant : changement direct', { old: true }], ['after', 'Après : fondu', {}]];
const kMoveQuestion = 'Entends-tu un clic, un trou ou une bosse quand le réglage change ? Dans lequel des deux ?';
const transitions = [
    { name: 'modes', kinds: ['synth'], title: '1. Synthé, les cinq modes à tour de rôle, un changement tous les deux temps', settings: ['mode=Clean', 'time_sync=1/8.'], moves: turns(2, 'mode=Tape', 'mode=Digital', 'mode=Diffuse', 'mode=Bucket', 'mode=Clean') },
    { name: 'burst', kinds: ['bass'], title: '2. Basse, changements de mode en rafale, à la double croche', settings: ['mode=Clean', 'time_sync=1/8.'], moves: turns(0.25, 'mode=Tape', 'mode=Digital', 'mode=Diffuse', 'mode=Bucket', 'mode=Clean') },
    { name: 'drive', kinds: ['vocal'], title: '3. Voix dans Tape, Drive de 0 à 100 % et retour, tous les quatre temps', settings: ['mode=Tape', 'time_sync=1/4', 'drive=0'], moves: turns(4, 'drive=100', 'drive=0'),
        question: 'Quand Drive change, l’écho déjà lancé change-t-il de niveau d’un coup ? Lequel des deux suit ton geste de la façon la plus naturelle ?' },
    { name: 'effects', kinds: ['chords', 'synth'], title: '4. Accords dans Clean, un effet de Motion après l’autre', settings: ['mode=Clean', 'time_sync=1/8.'], moves: turns(2, 'motion_type=Phaser', 'motion_type=Shift', 'motion_type=Filter', 'motion_type=Pitch', 'motion_type=Off'),
        items: [['loop', 'Effets dans la boucle', { settings: ['motion_place=Loop'] }], ['post', 'Effets après la boucle', { settings: ['motion_place=Post'] }]],
        question: 'Les passages d’un effet à l’autre s’enchaînent-ils sans accident ? Lequel gêne ?' },
    { name: 'stereo', kinds: ['drums'], title: '5. Batterie dans Tape, la stéréo change tous les quatre temps', settings: ['mode=Tape', 'time_sync=1/8.'],
        items: [['turns', 'Straight, Wide, Ping-pong', {}], ['width', 'Ping-pong, Width de 0 à 200 %', { settings: ['stereo=Ping-pong'], moves: turns(4, 'width=0', 'width=200', 'width=100') }]],
        moves: turns(4, 'stereo=Wide', 'stereo=Ping-pong', 'stereo=Straight'), question: 'Le passage d’un réglage à l’autre est-il propre ? Ping-pong reste-t-il équilibré entre les deux côtés ?' },
].map((scene) => ({ question: kMoveQuestion, items: kMovePair, ...scene, matched: true, points: kSteady }));

const sets = {
    transitions: {
        title: 'Converse · CNVS-22, les réglages qui changent en jouant',
        intro: 'Cinq groupes de deux extraits, chacun au tempo de son propre son. Dans les groupes 1 à 3, les deux extraits font exactement les mêmes gestes : l’un avec l’ancien moteur, l’autre avec le nouveau. Les groupes 4 et 5 ne comparent pas deux versions : ils demandent si les passages sont propres.',
        scenes: transitions,
    },
    dialogue: {
        title: 'Converse · CNVS-21, le dialogue avec l’écho',
        intro: 'Quatre groupes, du plus rapide au plus lent, trois extraits chacun. Une phrase découpée dans tes sons joue quatre notes, puis se tait pendant une mesure. La référence est le même rendu SANS ducking : commence par elle. Le direct a le même niveau partout ; seul l’écho change, donc ces extraits ne sont volontairement pas égalisés.',
        scenes: dialogue,
    },
    stereo: {
        title: 'Converse · CNVS-20, la stéréo sur tes sons',
        intro: 'Huit groupes, à écouter dans l’ordre, au casque puis sur enceintes si tu peux. Les groupes 1 à 3 choisissent le décalage de Wide. Les groupes 4 et 5 sont en mono, avec un même gain pour tous les extraits : seul l’écho change de niveau. Les autres groupes sont à niveau égal.',
        scenes: stereo,
    },
    wild: {
        title: 'Converse · CNVS-15, l’emballement joué sur tes sons',
        intro: 'Des paires à l’aveugle, avec le même geste sur Feedback. Baisse le volume avant de commencer : certains extraits montent très fort. Dans une paire, le direct a le même niveau des deux côtés ; seul l’écho diffère, y compris en niveau.',
        scenes: wild,
    },
    digital: {
        title: 'Converse · CNVS-15, Digital éclairci et Diffuse comparé',
        intro: 'Six paires sur Digital, puis deux groupes pour comprendre ce qui sonne faux dans Diffuse. Baisse le volume avant les paires où Feedback est joué. En usage courant, les extraits sont à niveau égal ; quand Feedback est joué, seul le direct l’est.',
        scenes: [
            digital('steady-drums', ['drums'], 'Digital sur batterie, usage courant', '1/8.', kSteady),
            digital('steady-keys', ['synth'], 'Digital sur piano, usage courant', '1/8.', kSteady),
            digital('steady-bass', ['bass'], 'Digital sur basse, usage courant', '1/8.', kSteady),
            digital('played-drums', ['drums'], 'Digital sur batterie, Feedback joué', '1/8', kPlayed),
            digital('played-synth', ['synth'], 'Digital sur synthé, Feedback joué', '1/8.', kPlayed),
            digital('played-vocal', ['vocal'], 'Digital sur voix, Feedback joué', '1/8.', kPlayed),
            { name: 'chords', kinds: ['chords'], title: 'Le synthé qui sonnait faux, dans les cinq modes', settings: ['time_sync=1/4'], points: [[2.5, 0.45], [4, 0.9], [9, 0.9], [9.3, 0.4], [12, 0.4], [12.02, 0]], items: modes, matched: true,
                question: 'Tous sonnent-ils faux, ou seulement certains ? Lesquels ? Écoute surtout quand les accords changent.' },
            { name: 'chords-diffuse', kinds: ['chords'], title: 'Le même synthé dans Diffuse, avec trois réglages', settings: ['mode=Diffuse'], points: kSteady, matched: true,
                question: 'Quel extrait sonne juste ? Cela dit si le coupable est le mouvement de hauteur ou l’écho qui déborde sur l’accord suivant.',
                items: [['open', 'Wobble 35, Time 1/4', { settings: ['time_sync=1/4'] }], ['still', 'Wobble 0, Time 1/4', { settings: ['time_sync=1/4', 'wobble=0'] }], ['short', 'Wobble 35, Time 1/16, écho plus court', { settings: ['time_sync=1/16'] }]] },
        ],
    },
};
const set = sets[setName];
if (!set) {
    console.error(`unknown set "${setName}": ${Object.keys(sets).join(', ')}`);
    process.exit(1);
}
if (!before && set.scenes.some((s) => (s.items ?? kPair).some(([, , { old }]) => old))) {
    console.error('set CONVERSE_BEFORE to the tools directory of an older build: see the top of this file');
    process.exit(1);
}

const toMono = ([left, right]) => { const m = left.map((x, i) => 0.5 * (x + right[i])); return [m, m]; };
const groups = await Promise.all(set.scenes.map((scene) => ({ items: kPair, ...scene, sample: pick(scene.kinds), beside: scene.with && pick(scene.with) }))
    .filter((s) => s.sample && (!s.with || s.beside)).map(async (s) => {
        const bpm = s.beside?.bpm ?? s.bpm ?? s.sample.bpm;
        const source = s.bpm ? phrase(s.sample, s.bpm) : lay(s.sample, s.once ? Math.min(kSeconds, 240 / bpm) : kSeconds, bpm);
        const file = (what) => `${s.name}-${what}.wav`, raw = (what) => join(out, 'raw', file(what));
        writeWav(raw('dry'), source);
        const tail = Math.max(0, kTail + kSeconds - source[0].length / kRate), all = s.reference ? [s.reference, ...s.items] : s.items;
        await Promise.all(all.map(([what, , { old, most = 125, settings = [], moves = s.moves }]) => run(join(resolve(old ? before : 'build/release/tools'), 'converse-render'),
            [raw('dry'), raw(what), 'mix=45', ...s.settings, ...settings, 'feedback=70', '--tempo', String(bpm), '--tail', tail.toFixed(3), ...played(s.points ?? kPlayed, most), ...(moves?.(60 / bpm) ?? [])])));
        const names = ['dry', ...all.map(([what]) => what)];
        if (s.matched) {
            await run('build/release/tools/converse-match', ['--target', '-20', '--ceiling', '-1', ...names.flatMap((what) => [raw(what), join(out, file(what))])]);
        } else {
            const beside = s.beside && lay(s.beside, kSeconds + kTail, bpm);
            const rendered = names.map((what) => [what, (s.mono ? toMono(readWav(raw(what))) : readWav(raw(what))).map((c, k) => (beside ? c.map((x, n) => x + 0.7 * beside[k][n]) : c))]);
            // One gain for all: matched one by one, the rise that is judged here would be taken away.
            const gain = kPeak / Math.max(...rendered.map(([, c]) => peakOf(c)));
            for (const [what, c] of rendered) writeWav(join(out, file(what)), c.map((x) => x.map((v) => v * gain)));
        }
        return {
            title: s.title, question: s.question ?? 'Lequel s’emballe comme tu l’attends ? Lequel est le plus jouable ? Note ce qui manque ou ce qui va trop loin.',
            reference: file(s.reference?.[0] ?? 'dry'), items: s.items.map(([what, label]) => ({ label, file: file(what) })),
        };
    }));

writeFileSync(join(out, 'manifest.json'), JSON.stringify({
    title: set.title,
    intro: set.intro,
    matched: set.scenes.every((s) => s.matched), // the page only says so when it is true
    groups,
}, null, 2));
await run(process.execPath, ['tools/listening-page.mjs', join(out, 'manifest.json'), join(out, 'index.html')]);
console.log(`${groups.length} groups in ${out}`);
