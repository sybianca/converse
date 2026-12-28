// SPDX-License-Identifier: AGPL-3.0-only
// What each listening session plays. A group: a source, settings common to all, and one line per render.

const kNeutral = ['mode=Clean', 'drive=0', 'wear=0', 'wobble=0'];
const cnvs11 = {
    title: 'Converse · CNVS-11, la boucle Clean',
    intro: 'Quatre groupes, à écouter dans l’ordre. La référence est la source sans écho.',
    groups: [
    {
        source: 'phrase', tail: 5, base: [...kNeutral, 'time=375', 'feedback=68', 'mix=50'],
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
        source: 'snare', tail: 14, base: [...kNeutral, 'time=250', 'mix=50'],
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
        source: 'drums', tail: 3, base: [...kNeutral, 'time_sync=1/8', 'feedback=52', 'mix=32'],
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
        source: 'pad', tail: 5, base: [...kNeutral, 'time=375', 'feedback=68', 'mix=50'],
        title: 'Nappe : la dérive et le mouvement de Time',
        question: 'La dérive est-elle lente et légère, ou gênante ? Un des extraits change de Time à 4 s puis à 6 s : entends-tu un cran, un clic, un trou ?',
        items: [
            ['neutral', 'Neutre', []],
            ['wobble-35', 'Wobble 35', ['wobble=35']],
            ['wobble-100', 'Wobble 100', ['wobble=100']],
            ['time-moves', 'Time de 375 à 250 ms à 4 s, puis 500 ms à 6 s', ['--at', '4', 'time=250', '--at', '6', 'time=500']],
        ],
    },
    ],
};

const kModes = ['Clean', 'Bucket', 'Tape', 'Digital', 'Diffuse'];
const eachMode = (settings) => kModes.map((mode) => [mode.toLowerCase(), mode, [`mode=${mode}`, ...settings]]);
const firstAndFifth = (source, seconds, name) => ({
    source, seconds, name: `${source}-1-5`, tail: 0, base: ['time=2000', '--repeats', '1,5'],
    title: `${name} : la première répétition, puis la cinquième`,
    question: 'Chaque extrait joue la première répétition, puis la cinquième, au même niveau. La cinquième est-elle un son nouveau ? Quel mode crois-tu entendre ?',
    items: eachMode([]),
});

const cnvs12 = {
    title: 'Converse · CNVS-12, les cinq modes',
    intro: 'Six groupes, à écouter dans l’ordre. Chaque groupe contient les cinq modes, dans un ordre tiré au sort. La référence est la source sans écho.',
    groups: [
        {
            source: 'pluck', name: 'voice', tail: 4, base: ['time=375', 'feedback=68', 'mix=50', 'drive=0', 'wear=0', 'wobble=0'],
            title: 'La voix de chaque mode : Drive, Wear et Wobble à 0',
            question: 'Un extrait est neutre. Les autres ont-ils chacun une couleur reconnaissable, même sans usure ?',
            items: eachMode([]),
        },
        firstAndFifth('pluck', 1.5, 'Phrase brillante'),
        firstAndFifth('drums', 1.5, 'Batterie'),
        firstAndFifth('pad', 2, 'Nappe'),
        {
            source: 'phrase', name: 'default', tail: 5, base: ['time=375', 'feedback=68', 'mix=50'],
            title: 'En situation : réglages d’ouverture',
            question: 'Drive 30, Wear 55, Wobble 35. Dans lequel la phrase et son écho se répondent-ils le mieux ?',
            items: eachMode([]),
        },
        {
            source: 'drums', name: 'pushed', tail: 5, base: ['time_sync=1/8.', 'feedback=80', 'mix=45', 'drive=60', 'wear=90', 'wobble=70'],
            title: 'Poussé : Drive 60, Wear 90, Wobble 70',
            question: 'Le caractère est-il franc sans devenir pénible ? Quel extrait va trop loin, ou pas assez ?',
            items: eachMode([]),
        },
    ],
};

// Two renders of the same settings: the engine of the last listening session, then this one.
const beforeAndAfter = (source, name, title, seconds, tail, settings) => ({
    source, seconds, name, tail, base: settings,
    title: `${title} : avant ou après l’ajustement`,
    question: 'Deux versions du même réglage. Laquelle préfères-tu, et entends-tu vraiment une différence ?',
    items: [['before', 'Avant (écoute de CNVS-12)', [], { before: true }], ['after', 'Après (CNVS-13)', []]],
});

// Time follows `at(seconds)`, one value every 5 ms.
const curve = (from, to, at) => {
    const steps = [];
    for (let i = 0; i <= Math.round((to - from) * 200); ++i)
        steps.push('--at', (from + i / 200).toFixed(3), `time=${at(i / 200).toFixed(3)}`);
    return steps;
};
const kFirstAndFifth = ['time=2000', '--repeats', '1,5'], kOpening = ['time=375', 'feedback=68', 'mix=50'];
const kPushed = ['time_sync=1/8.', 'feedback=80', 'mix=45', 'drive=60', 'wear=90', 'wobble=70'];
const moves = (name, title, question, settings) => ({
    source: 'pad', name, tail: 5, base: [...kOpening, ...settings], title: `Nappe : ${title}`, question, items: eachMode([]),
});

const cnvs13 = {
    title: 'Converse · CNVS-13, le mouvement de Time',
    intro: 'Dix groupes, à écouter dans l’ordre. Les six premiers comparent deux versions d’un même mode. Les quatre derniers font bouger Time dans les cinq modes. La référence est la source sans écho.',
    groups: [
        beforeAndAfter('pluck', 'bucket-1-5', 'Bucket, phrase brillante, répétitions 1 puis 5', 1.5, 0, ['mode=Bucket', ...kFirstAndFifth]),
        beforeAndAfter('phrase', 'bucket-opening', 'Bucket, réglages d’ouverture', undefined, 5, ['mode=Bucket', ...kOpening]),
        beforeAndAfter('drums', 'bucket-pushed', 'Bucket poussé', undefined, 5, ['mode=Bucket', ...kPushed]),
        beforeAndAfter('pluck', 'tape-1-5', 'Tape, phrase brillante, répétitions 1 puis 5', 1.5, 0, ['mode=Tape', ...kFirstAndFifth]),
        beforeAndAfter('pad', 'tape-1-5', 'Tape, nappe, répétitions 1 puis 5', 2, 0, ['mode=Tape', ...kFirstAndFifth]),
        beforeAndAfter('drums', 'tape-pushed', 'Tape poussé', undefined, 5, ['mode=Tape', ...kPushed]),
        moves('fast', 'Time saute de 375 à 250 ms à 4 s',
            'Un geste brusque. Le mouvement a-t-il un caractère propre à chaque extrait ? Entends-tu un clic, un trou ou un souffle aigu ?', ['--at', '4', 'time=250']),
        moves('slow', 'Time descend lentement de 375 à 250 ms, de 3 à 7 s',
            'Un geste lent. Le mouvement est-il continu, ou entends-tu des crans ?', curve(3, 7, (t) => 375 * (250 / 375) ** (t / 4))),
        moves('return', 'Time saute de 375 à 250 ms à 3 s, puis revient à 5 s',
            'Un aller et retour. La hauteur revient-elle bien à sa place, et le geste donne-t-il envie d’être joué ?', ['--at', '3', 'time=250', '--at', '5', 'time=375']),
        moves('automation', 'Time ondule sans arrêt entre 375 et 250 ms, un cycle par seconde, à partir de 2 s',
            'Une automation continue. Lequel est musical, lequel est pénible ?', curve(2, 9, (t) => 312.5 + 62.5 * Math.cos(2 * Math.PI * t))),
    ],
};

// After the CNVS-13 session: Bucket starts its slow gestures gently. Before: commit 5d59476.
const cnvs13Bucket = {
    title: 'Converse · CNVS-13, Bucket corrigé',
    intro: 'Deux groupes courts. Deux versions du même geste, dans un ordre tiré au sort. La référence est la source sans écho.',
    groups: [
        ['slow', 'Time descend lentement de 375 à 250 ms, de 3 à 7 s', curve(3, 7, (t) => 375 * (250 / 375) ** (t / 4))],
        ['automation', 'Time ondule entre 375 et 250 ms, un cycle par seconde, à partir de 2 s', curve(2, 9, (t) => 312.5 + 62.5 * Math.cos(2 * Math.PI * t))],
    ].map(([name, title, settings]) => ({
        source: 'pad', name, tail: 5, base: ['mode=Bucket', ...kOpening, ...settings], title: `Bucket : ${title}`,
        question: 'Lequel est le moins cranté ?',
        items: [['before', 'Avant (première écoute de CNVS-13)', [], { before: true }], ['after', 'Après correction', []]],
    })),
};

// Loop against Post, everything else at the opening settings.
const loopAndPost = (source, name, title, settings, question) => ({
    source, name, tail: 6, base: [...kOpening, ...settings], title, question,
    items: [['loop', 'Loop : chaque répétition est transformée à nouveau', ['motion_place=Loop']],
        ['post', 'Post : toutes les répétitions reçoivent la même transformation', ['motion_place=Post']]],
});
const kWhich = 'Dans quel extrait la transformation s’accumule-t-elle ? Lequel préfères-tu ?';

const cnvs14 = {
    title: 'Converse · CNVS-14, Motion : Loop contre Post',
    intro: 'Huit paires : quatre effets, deux sources chacun, dans le mode d’ouverture (Tape). Loop et Post sont tirés au sort. La référence est la source sans écho. À la fin, une question d’ensemble : un chorus manque-t-il vraiment ?',
    groups: [
        loopAndPost('pad', 'phaser', 'Phaser sur nappe, réglages par défaut', ['motion_type=Phaser'], kWhich),
        loopAndPost('phrase', 'phaser', 'Phaser sur phrase, Depth 100, Resonance 60, un cycle en 2 s', ['motion_type=Phaser', 'phaser_depth=100', 'phaser_res=60', 'motion_rate=0.5'], kWhich),
        loopAndPost('pad', 'filter', 'Filter sur nappe, passe-bas par défaut', ['motion_type=Filter', 'filter_res=45'], `${kWhich} L’écho disparaît-il trop vite dans l’un des deux ?`),
        loopAndPost('drums', 'filter', 'Filter sur batterie, passe-bande à 1 200 Hz', ['motion_type=Filter', 'filter_res=45', 'filter_type=BP', 'filter_freq=1200', 'motion_rate=0.5'], kWhich),
        loopAndPost('phrase', 'shift', 'Shift sur phrase, +35 Hz', ['motion_type=Shift'], kWhich),
        loopAndPost('snare', 'shift', 'Shift sur caisse claire, −120 Hz, Feedback 85', ['motion_type=Shift', 'shift_hz=-120', 'feedback=85'], kWhich),
        loopAndPost('phrase', 'pitch', 'Pitch sur phrase, +12 demi-tons', ['motion_type=Pitch'], `${kWhich} Le grain est-il plaisant ou gênant ?`),
        loopAndPost('drums', 'pitch', 'Pitch sur batterie, −5 demi-tons, grain de 22 ms', ['motion_type=Pitch', 'pitch_semi=-5', 'pitch_grain=22'], `${kWhich} Le grain est-il plaisant ou gênant ?`),
    ],
};

// Feedback turned at a steady pace from 90 to 110 %, along the law of SPEC.md.
const lawOfFeedback = (travel) => (travel <= 0.9 ? 80 + (travel - 0.5) * 55 : 102 + (travel - 0.9) * 80);
const kTravelAt90 = 0.5 + 10 / 55;
const turnUp = (from, to) => {
    const steps = [];
    for (let i = 0; i <= Math.round((to - from) * 100); ++i)
        steps.push('--at', (from + i / 100).toFixed(2), `feedback=${lawOfFeedback(kTravelAt90 + (1 - kTravelAt90) * i / ((to - from) * 100)).toFixed(3)}`);
    return steps;
};
const runaway = (name, title, question, settings, items = eachMode([])) => ({
    source: 'snare', name, tail: 16, base: ['time=250', 'mix=50', ...settings], title: `Caisse claire : ${title}`, question, items,
});

const cnvs15 = {
    title: 'Converse · CNVS-15, l’emballement et le calme',
    intro: 'Cinq groupes sur la caisse claire. Commence à volume modéré : ces extraits montent. Dans chacun, Feedback revient à 0 d’un seul geste à la fin.',
    groups: [
        runaway('approach', 'Feedback tourné de 90 à 110 % en 8 s, tenu jusqu’à 12 s, puis 0', 'Le bouton avance à vitesse constante. L’approche des 100 % est-elle jouable : sens-tu le moment où l’écho bascule ? Dans quel extrait ne bascule-t-il pas assez ?',
            [...['feedback=90'], ...turnUp(0, 8), '--at', '12', 'feedback=0']),
        runaway('held-104', 'Feedback 104, puis 0 à 12 s', 'Clean t’avait paru « trop linéaire » à 104 %, sans usure. Ici, tout est aux réglages d’ouverture. Dans quel extrait le son évolue-t-il, dans lequel se fige-t-il ou s’éteint-il ?',
            ['feedback=104', '--at', '12', 'feedback=0']),
        runaway('held-110', 'Feedback 110, puis 0 à 12 s', 'Le maximum. L’emballement est-il franc dans chaque extrait ? Le calme revient-il assez vite ?',
            ['feedback=110', '--at', '12', 'feedback=0']),
        runaway('neutral-104', 'Clean à 104 %, sans usure ou avec', 'Trois Clean. Lequel est vivant, lequel est trop régulier ?',
            ['mode=Clean', 'feedback=104', '--at', '12', 'feedback=0'],
            [['still', 'Drive, Wear et Wobble à 0', ['drive=0', 'wear=0', 'wobble=0']], ['wobble', 'Wobble 35 seul', ['drive=0', 'wear=0']], ['worn', 'Drive 30, Wear 25, Wobble 35', ['wear=25']]]),
        runaway('motion', 'Clean à 110 %, avec Shift ou Pitch dans la boucle, puis 0 à 12 s', 'L’écho se transforme en montant. Lequel est un son nouveau, lequel va trop loin ?',
            ['mode=Clean', 'drive=0', 'wear=0', 'wobble=0', 'feedback=110', '--at', '12', 'feedback=0'],
            [['shift-up', 'Shift +35 Hz', ['motion_type=Shift']], ['shift-down', 'Shift −120 Hz', ['motion_type=Shift', 'shift_hz=-120']],
                ['pitch-octave', 'Pitch −12', ['motion_type=Pitch', 'pitch_semi=-12']], ['pitch-up', 'Pitch +1', ['motion_type=Pitch', 'pitch_semi=1']]]),
    ],
};

// Trial: Tape gives back what its filters take at each pass, so that it feeds itself from about 100 %. Before: commit 052f8d8.
const tapeTrial = (source, name, title, question, tail, settings, seconds) => ({
    source, name, seconds, tail, base: ['mode=Tape', ...settings], title: `Tape : ${title}`, question,
    items: [['before', 'Tape actuel', [], { before: true }], ['after', 'Essai : s’entretient dès 100 % environ', []]],
});
const cnvs15Tape = {
    title: 'Converse · CNVS-15, essai sur Tape',
    intro: 'Six paires, le Tape actuel contre un essai qui perd moins à chaque passage. Trois sur l’emballement, trois sur l’usage courant. La référence est la source sans écho. Commence à volume modéré.',
    groups: [
        tapeTrial('snare', 'approach', 'Feedback tourné de 90 à 110 % en 8 s, tenu jusqu’à 12 s, puis 0', 'Dans lequel sens-tu l’écho basculer ? Lequel est le plus jouable ?', 16,
            ['time=250', 'mix=50', 'feedback=90', ...turnUp(0, 8), '--at', '12', 'feedback=0']),
        tapeTrial('snare', 'held-104', 'Feedback 104, puis 0 à 12 s', 'Lequel préfères-tu à ce réglage ?', 16, ['time=250', 'mix=50', 'feedback=104', '--at', '12', 'feedback=0']),
        tapeTrial('phrase', 'held-110', 'phrase, Feedback 110, puis 0 à 12 s', 'L’emballement est-il musical ou envahissant ?', 12, ['time=375', 'mix=50', 'feedback=110', '--at', '12', 'feedback=0']),
        tapeTrial('phrase', 'opening', 'réglages d’ouverture', 'Entends-tu une différence ? Lequel préfères-tu ?', 6, kOpening),
        tapeTrial('pad', 'opening', 'nappe, réglages d’ouverture', 'Entends-tu une différence ? Lequel préfères-tu ?', 6, kOpening),
        tapeTrial('drums', 'pushed', 'poussé, Drive 60, Wear 90, Wobble 70', 'Tu avais noté 5/5 le Tape actuel ici. Lequel préfères-tu ?', 6, kPushed),
    ],
};

export const listeningSets = { 'cnvs-11': cnvs11, 'cnvs-12': cnvs12, 'cnvs-13': cnvs13, 'cnvs-13-bucket': cnvs13Bucket, 'cnvs-14': cnvs14, 'cnvs-15': cnvs15, 'cnvs-15-tape': cnvs15Tape };
export const latestSet = 'cnvs-15-tape';
