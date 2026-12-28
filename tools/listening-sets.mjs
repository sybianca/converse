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

export const listeningSets = { 'cnvs-11': cnvs11, 'cnvs-12': cnvs12 };
export const latestSet = 'cnvs-12';
