// SPDX-License-Identifier: AGPL-3.0-only
// Builds a self-contained blind listening page, opened by file://, from a JSON manifest.
//     node tools/listening-page.mjs manifest.json output.html
import { createHash } from 'node:crypto';
import { readFileSync, realpathSync, statSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

const kMaxItemsPerGroup = 26; // one letter each

export function escapeHtml(text) {
    return text.replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
}

// Returns the list of readable errors; empty when the manifest can be used. Audio paths are relative to baseDir.
export function validateManifest(manifest, baseDir) {
    const errors = [];
    const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);
    const checkKeys = (object, known, where) => {
        for (const key of Object.keys(object))
            if (!known.includes(key)) errors.push(`${where}: unknown key "${key}"`);
    };
    const checkText = (value, where) => {
        if (typeof value !== 'string' || value.trim() === '') errors.push(`${where}: expected a non-empty string`);
    };
    const checkFile = (path, where) => {
        if (typeof path !== 'string' || path === '') {
            errors.push(`${where}: expected a file path`);
        } else if (/^([a-z][a-z0-9+.-]*:|[\\/])/i.test(path)) {
            errors.push(`${where}: "${path}" must be a path relative to the output page`);
        } else if (!statSync(resolve(baseDir, path), { throwIfNoEntry: false })?.isFile()) {
            errors.push(`${where}: file not found: ${resolve(baseDir, path)}`);
        }
    };

    if (!isObject(manifest)) return ['manifest: expected a JSON object'];
    checkKeys(manifest, ['title', 'intro', 'groups', 'matched'], 'manifest');
    checkText(manifest.title, 'title');
    if (manifest.intro !== undefined && typeof manifest.intro !== 'string') errors.push('intro: expected a string');
    if (manifest.matched !== undefined && typeof manifest.matched !== 'boolean') errors.push('matched: expected true or false');
    if (!Array.isArray(manifest.groups) || manifest.groups.length === 0) {
        errors.push('groups: expected a non-empty array');
        return errors;
    }

    manifest.groups.forEach((group, g) => {
        const where = `groups[${g}]`;
        if (!isObject(group)) {
            errors.push(`${where}: expected an object`);
            return;
        }
        checkKeys(group, ['title', 'question', 'reference', 'items'], where);
        checkText(group.title, `${where}.title`);
        checkText(group.question, `${where}.question`);
        if (group.reference !== undefined) checkFile(group.reference, `${where}.reference`);
        if (!Array.isArray(group.items) || group.items.length === 0 || group.items.length > kMaxItemsPerGroup) {
            errors.push(`${where}.items: expected 1 to ${kMaxItemsPerGroup} items`);
            return;
        }
        group.items.forEach((item, i) => {
            const at = `${where}.items[${i}]`;
            if (!isObject(item)) {
                errors.push(`${at}: expected an object`);
                return;
            }
            checkKeys(item, ['label', 'file'], at);
            checkText(item.label, `${at}.label`);
            checkFile(item.file, `${at}.file`);
        });
    });
    return errors;
}

// Runs in the browser. Serialised into the page, so it must not use anything from this module.
function client() {
    const bytes = Uint8Array.from(atob(document.getElementById('data').textContent.trim()), (c) => c.charCodeAt(0));
    const data = JSON.parse(new TextDecoder().decode(bytes));
    const storageKey = 'converse-ecoute:' + data.key;
    let notes = {};
    try {
        notes = JSON.parse(localStorage.getItem(storageKey)) || {};
    } catch {
        notes = {}; // storage may be refused under file://
    }
    const save = () => {
        try {
            localStorage.setItem(storageKey, JSON.stringify(notes));
        } catch {
            // Notes then last as long as the page does.
        }
    };

    const loop = document.getElementById('loop');
    const copyStatus = document.getElementById('copy-status');
    const fallback = document.getElementById('copy-fallback');
    const showFallback = document.getElementById('copy-show');

    const make = (tag, text, className) => {
        const element = document.createElement(tag);
        if (text !== undefined) element.textContent = text;
        if (className) element.className = className;
        return element;
    };

    // Unbiased integer in [0, n).
    const randomBelow = (n) => {
        const word = new Uint32Array(1);
        const limit = Math.floor(0x100000000 / n) * n;
        do crypto.getRandomValues(word);
        while (word[0] >= limit);
        return word[0] % n;
    };

    const clock = (seconds) => {
        const s = Number.isFinite(seconds) ? Math.floor(seconds) : 0;
        return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');
    };

    const groups = [];
    let active = null;

    const refresh = (group) => {
        const audio = group.current.audio;
        const playing = !audio.paused && !audio.ended;
        group.play.textContent = playing ? 'Pause' : 'Lecture';
        const duration = Number.isFinite(audio.duration) ? audio.duration : 0;
        group.seek.value = duration > 0 ? String(Math.round((audio.currentTime / duration) * 1000)) : '0';
        group.time.textContent = clock(audio.currentTime) + ' / ' + clock(duration);
        for (const track of group.tracks) track.button.setAttribute('aria-pressed', String(track === group.current));
    };

    const reportFailures = (group) => {
        const failed = group.tracks.filter((t) => t.failed);
        group.error.hidden = failed.length === 0;
        if (failed.length === 0) return;
        const names = failed.map((t) => (group.revealed && t.item ? `${t.name} (${t.item.file})` : t.name));
        group.error.textContent = 'Impossible de charger : ' + names.join(', ')
            + '. Vérifie que les fichiers WAV sont toujours à leur place à côté de cette page.';
    };

    const setActive = (group) => {
        active = group;
        for (const other of groups) other.section.className = other === group ? 'group active' : 'group';
    };

    const play = (group) => {
        for (const other of groups)
            if (other !== group) for (const track of other.tracks) track.audio.pause();
        group.current.audio.loop = loop.checked;
        const started = group.current.audio.play();
        if (started) started.catch(() => refresh(group));
    };

    const toggle = (group) => {
        setActive(group);
        if (group.current.audio.paused || group.current.audio.ended) play(group);
        else group.current.audio.pause();
        refresh(group);
    };

    // Changes of excerpt keep the playback position, so that the same moment can be compared.
    const choose = (group, track) => {
        setActive(group);
        const old = group.current;
        if (track === old) return;
        const wasPlaying = !old.audio.paused && !old.audio.ended;
        if (!old.failed) group.position = old.audio.currentTime;
        old.audio.pause();
        group.current = track;
        const duration = track.audio.duration;
        let position = group.position;
        if (Number.isFinite(duration) && duration > 0 && position >= duration)
            position = loop.checked ? position % duration : 0;
        track.audio.currentTime = position;
        if (wasPlaying) play(group);
        refresh(group);
    };

    const addTrack = (group, key, name, src, item) => {
        const audio = new Audio(); // never attached to the page: its source stays out of the visible document
        audio.preload = 'auto';
        audio.src = src;
        const button = make('button', key === '0' ? 'Référence' : key, 'track');
        button.type = 'button';
        button.setAttribute('aria-label', name);
        button.setAttribute('aria-keyshortcuts', key);
        button.setAttribute('data-player', '');
        const track = { key, name, audio, button, item, failed: false };
        button.addEventListener('click', () => choose(group, track));
        for (const event of ['play', 'pause', 'ended', 'timeupdate', 'loadedmetadata'])
            audio.addEventListener(event, () => {
                if (track === group.current) refresh(group);
            });
        audio.addEventListener('error', () => {
            track.failed = true;
            reportFailures(group);
        });
        group.tracks.push(track);
        return track;
    };

    const addNotes = (group, track, id) => {
        const saved = notes[id] || {};
        const entry = () => (notes[id] = notes[id] || {});
        const box = make('fieldset');
        box.append(make('legend', track.name));
        track.reveal = make('p', '', 'real');
        track.reveal.hidden = true;
        const rating = make('div', undefined, 'rating');
        rating.append(make('span', 'Note :'));
        for (const value of ['', '1', '2', '3', '4', '5']) {
            const label = make('label');
            const radio = make('input');
            radio.type = 'radio';
            radio.name = 'rating-' + id;
            radio.value = value;
            radio.checked = (saved.rating || '') === value;
            radio.addEventListener('change', () => {
                entry().rating = value;
                save();
            });
            label.append(radio, make('span', value === '' ? 'aucune' : value));
            rating.append(label);
        }
        const note = make('textarea');
        note.rows = 2;
        note.value = saved.note || '';
        note.setAttribute('aria-label', 'Remarque sur ' + track.name);
        note.setAttribute('placeholder', 'Ta remarque');
        note.addEventListener('input', () => {
            entry().note = note.value;
            save();
        });
        box.append(track.reveal, rating, note);
        box.addEventListener('focusin', () => setActive(group));
        group.body.append(box);
        track.id = id;
    };

    data.groups.forEach((source, g) => {
        const group = {
            title: source.title,
            section: document.getElementById('group-' + g),
            body: document.getElementById('body-' + g),
            tracks: [],
            position: 0,
            revealed: false,
        };
        groups.push(group);

        if (source.reference) addTrack(group, '0', 'Référence', source.reference, null);
        const order = source.items.map((item, i) => ({ item, i }));
        for (let i = order.length - 1; i > 0; --i) {
            const j = randomBelow(i + 1);
            [order[i], order[j]] = [order[j], order[i]];
        }
        const shuffled = order.map(({ item, i }, rank) => {
            const letter = String.fromCharCode(65 + rank);
            const track = addTrack(group, letter, 'Extrait ' + letter, item.src, item);
            track.original = i;
            return track;
        });
        group.current = group.tracks[0];

        const choices = make('div', undefined, 'row');
        choices.append(...group.tracks.map((t) => t.button));
        const transport = make('div', undefined, 'row');
        group.play = make('button', 'Lecture', 'play');
        group.play.type = 'button';
        group.play.setAttribute('data-player', '');
        group.play.addEventListener('click', () => toggle(group));
        group.seek = make('input', undefined, 'seek');
        group.seek.type = 'range';
        group.seek.setAttribute('min', '0');
        group.seek.setAttribute('max', '1000');
        group.seek.setAttribute('aria-label', 'Position de lecture');
        group.seek.addEventListener('input', () => {
            const audio = group.current.audio;
            setActive(group);
            if (Number.isFinite(audio.duration))
                audio.currentTime = (Number(group.seek.value) / 1000) * audio.duration;
            refresh(group);
        });
        group.time = make('span', '', 'time');
        transport.append(group.play, group.seek, group.time);
        group.error = make('p', '', 'error');
        group.error.setAttribute('role', 'alert');
        group.error.hidden = true;
        group.body.append(choices, transport, group.error);

        for (const track of shuffled) addNotes(group, track, g + '.' + track.original);

        const reveal = make('button', 'Révéler', 'reveal');
        reveal.type = 'button';
        reveal.addEventListener('click', () => {
            group.revealed = true;
            for (const track of shuffled) {
                track.reveal.textContent = `${track.item.label} (${track.item.file})`;
                track.reveal.hidden = false;
            }
            reveal.disabled = true;
            reportFailures(group);
        });
        group.body.append(reveal);
        group.shuffled = shuffled;
        group.section.addEventListener('pointerdown', () => setActive(group));
        group.section.addEventListener('focusin', () => setActive(group));
        refresh(group);
    });
    setActive(groups[0]);

    loop.addEventListener('change', () => {
        for (const group of groups) group.current.audio.loop = loop.checked;
    });

    const report = () => {
        const lines = [data.title, ''];
        for (const group of groups) {
            lines.push(group.title + (group.revealed ? '' : ' (copié avant révélation)'));
            for (const track of group.shuffled) {
                const entry = notes[track.id] || {};
                lines.push(`- ${track.name} = ${track.item.label} [${track.item.file}]`
                    + ` : note ${entry.rating ? entry.rating + '/5' : 'aucune'}`
                    + (entry.note ? ` ; ${entry.note.replace(/\s*\n\s*/g, ' / ')}` : ''));
            }
            lines.push('');
        }
        return lines.join('\n');
    };

    const showText = () => {
        fallback.value = report();
        fallback.className = '';
        fallback.hidden = false;
        fallback.focus();
        fallback.select();
        showFallback.hidden = true;
        copyStatus.textContent = 'Copie automatique refusée : copie ce texte à la main.';
    };

    // When the clipboard API is refused: copy through an off-screen field, and only show the text, which holds
    // the real names, once everything is revealed or on explicit request.
    const copyByHand = () => {
        fallback.value = report();
        fallback.className = 'offscreen';
        fallback.hidden = false;
        fallback.select();
        let copied = false;
        try {
            copied = document.execCommand('copy');
        } catch {
            copied = false;
        }
        if (copied) {
            fallback.hidden = true;
            fallback.value = '';
            copyStatus.textContent = 'Notes copiées.';
        } else if (groups.every((g) => g.revealed)) {
            showText();
        } else {
            fallback.hidden = true;
            fallback.value = '';
            showFallback.hidden = false;
            copyStatus.textContent = 'La copie a été refusée. Le texte contient les vrais noms.';
        }
    };

    document.getElementById('copy').addEventListener('click', () => {
        if (navigator.clipboard && navigator.clipboard.writeText)
            navigator.clipboard.writeText(report()).then(() => {
                copyStatus.textContent = 'Notes copiées.';
            }, copyByHand);
        else
            copyByHand();
    });
    showFallback.addEventListener('click', showText);

    const typing = (target) => target.tagName === 'TEXTAREA' || (target.tagName === 'INPUT' && target.type === 'text');
    // Space keeps its usual meaning on controls that are not part of the player.
    const ownsSpace = (target) => (target.tagName === 'BUTTON' && target.getAttribute('data-player') === null)
        || (target.tagName === 'INPUT' && (target.type === 'radio' || target.type === 'checkbox'));

    document.addEventListener('keydown', (event) => {
        if (event.ctrlKey || event.metaKey || event.altKey || typing(event.target)) return;
        if (event.key === ' ') {
            if (ownsSpace(event.target)) return;
            event.preventDefault();
            if (!event.repeat) toggle(active);
            return;
        }
        const track = active.tracks.find((t) => t.key === event.key.toUpperCase());
        if (track) {
            event.preventDefault();
            choose(active, track);
        }
    });
    // Some browsers click a focused button on key release.
    document.addEventListener('keyup', (event) => {
        if (event.key === ' ' && !typing(event.target) && !ownsSpace(event.target)) event.preventDefault();
    });

    // Keeps the system's "now playing" panel from showing a file name.
    if (navigator.mediaSession && typeof MediaMetadata === 'function')
        navigator.mediaSession.metadata = new MediaMetadata({ title: data.title });
}

const kStyle = `
:root { color-scheme: dark; }
* { box-sizing: border-box; }
body { margin: 0 auto; max-width: 46rem; padding: 1rem; background: #1b1d20; color: #e8eaed;
  font: 1rem/1.5 system-ui, -apple-system, "Segoe UI", sans-serif; overflow-wrap: anywhere; }
h1 { font-size: 1.5rem; line-height: 1.25; }
h2 { font-size: 1.2rem; margin: 0 0 .25rem; }
[hidden] { display: none !important; }
.muted, .time, legend { color: #b4bac2; }
.group { background: #25282d; border: 1px solid #3a3f46; border-radius: 8px; padding: 1rem; margin: 1rem 0; }
.group.active { border-color: #8ab8ff; }
.row { display: flex; flex-wrap: wrap; gap: .5rem; align-items: center; margin: .75rem 0; }
button { font: inherit; color: #e8eaed; background: #363b42; border: 1px solid #7d848e; border-radius: 6px;
  min-width: 2.75rem; min-height: 2.75rem; padding: .25rem .9rem; cursor: pointer; }
button:disabled { color: #b4bac2; cursor: default; }
button[aria-pressed="true"] { background: #8ab8ff; border-color: #8ab8ff; color: #101214; font-weight: 700; }
:focus-visible { outline: 3px solid #ffd166; outline-offset: 2px; }
.seek { flex: 1 1 10rem; min-width: 0; accent-color: #8ab8ff; }
.time { font-variant-numeric: tabular-nums; }
fieldset { border: 1px solid #3a3f46; border-radius: 6px; margin: .75rem 0; min-width: 0; }
.rating { display: flex; flex-wrap: wrap; gap: .25rem 1rem; }
.rating label { display: inline-flex; gap: .3rem; align-items: center; min-height: 2rem; }
textarea { width: 100%; font: inherit; color: #e8eaed; background: #16181b; border: 1px solid #7d848e;
  border-radius: 6px; padding: .5rem; }
textarea::placeholder { color: #a2a9b2; }
.real { font-weight: 700; color: #ffd166; margin: 0 0 .25rem; }
.error { color: #ffb4a9; font-weight: 700; }
.offscreen { position: fixed; left: -100vw; top: 0; }
#copy-fallback:not(.offscreen) { min-height: 16rem; }
`;

export function buildPage(manifest) {
    // Encoding keeps labels and file names out of a casual reading of the page source.
    const toUrl = (path) => path.split(/[\\/]/).map(encodeURIComponent).join('/');
    const data = {
        key: createHash('sha256').update(JSON.stringify(manifest)).digest('hex').slice(0, 16),
        title: manifest.title,
        groups: manifest.groups.map((group) => ({
            title: group.title,
            reference: group.reference === undefined ? null : toUrl(group.reference),
            items: group.items.map(({ label, file }) => ({ label, file, src: toUrl(file) })),
        })),
    };
    const encoded = Buffer.from(JSON.stringify(data), 'utf8').toString('base64');
    const sections = manifest.groups.map((group, g) => `<section class="group" id="group-${g}" aria-labelledby="title-${g}">
<h2 id="title-${g}">${escapeHtml(group.title)}</h2>
<p>${escapeHtml(group.question)}</p>
<div id="body-${g}"></div>
</section>`).join('\n');
    const intro = manifest.intro ? `<p>${escapeHtml(manifest.intro)}</p>\n` : '';

    return `<!DOCTYPE html>
<!-- SPDX-License-Identifier: AGPL-3.0-only -->
<html lang="fr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${escapeHtml(manifest.title)}</title>
<style>${kStyle}</style>
</head>
<body>
<h1>${escapeHtml(manifest.title)}</h1>
${intro}<p class="muted">${manifest.matched === false ? '' : 'Les niveaux des extraits ont été égalisés en LUFS. '}Cette page n’affirme rien sur le son : à toi d’écouter. Dans chaque groupe, les extraits sont mélangés à chaque ouverture ; leurs vrais noms restent cachés jusqu’à « Révéler ».</p>
<p class="muted">Clavier, dans le groupe encadré : espace lance ou met en pause, les lettres choisissent un extrait, 0 choisit la référence.</p>
<noscript><p class="error">Cette page a besoin de JavaScript.</p></noscript>
<div class="row"><label><input type="checkbox" id="loop" checked> Lecture en boucle</label></div>
<main>
${sections}
</main>
<div class="row"><button type="button" id="copy">Copier mes notes</button><span id="copy-status" role="status"></span></div>
<button type="button" id="copy-show" hidden>Afficher le texte (dévoile les noms)</button>
<textarea id="copy-fallback" aria-label="Tes notes en texte brut" readonly hidden></textarea>
<script type="text/plain" id="data">${encoded}</script>
<script>
(${client.toString()})();
</script>
</body>
</html>
`;
}

function main(argv) {
    if (argv.length !== 2) {
        console.error('Usage: node tools/listening-page.mjs manifest.json output.html');
        return 1;
    }
    const [manifestPath, outputPath] = argv;
    let manifest;
    try {
        manifest = JSON.parse(readFileSync(manifestPath, 'utf8'));
    } catch (error) {
        console.error(`listening-page: cannot read ${manifestPath}: ${error.message}`);
        return 1;
    }
    const errors = validateManifest(manifest, dirname(resolve(outputPath)));
    if (errors.length > 0) {
        for (const error of errors) console.error(`listening-page: ${error}`);
        return 1;
    }
    try {
        writeFileSync(outputPath, buildPage(manifest));
    } catch (error) {
        console.error(`listening-page: cannot write ${outputPath}: ${error.message}`);
        return 1;
    }
    console.log(`listening-page: wrote ${outputPath}`);
    return 0;
}

if (process.argv[1] && import.meta.url === pathToFileURL(realpathSync(process.argv[1])).href)
    process.exitCode = main(process.argv.slice(2));
