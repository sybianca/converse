// SPDX-License-Identifier: AGPL-3.0-only
// Local, offline listening page for the ten factory settings.

const esc = (value) =>
    String(value ?? '').replace(
        /[&<>"']/g,
        (c) =>
            ({
                '&': '&amp;',
                '<': '&lt;',
                '>': '&gt;',
                '"': '&quot;',
                "'": '&#39;',
            })[c],
    );

export function factoryPage(rows) {
    if (!Array.isArray(rows) || rows.some((row) => !Number.isInteger(row.index) || row.index < 0 || row.index > 9))
        throw new TypeError('factoryPage expects rows with indices from 0 to 9');
    const cards = rows
        .map(
            (row, i) => `<article class="card" data-row="${i}">
      <header><span class="number">${String(i + 1).padStart(2, '0')}</span><div><h2>${esc(row.name)}</h2><p class="source">${esc(row.source)} · ${esc(row.bpm)} BPM</p></div></header>
      <p class="question">${esc(row.question)}</p>
      <div class="metrics"><button type="button" data-play aria-label="Écouter ${esc(row.name)} sur ${esc(row.source)}">▶ Écouter</button><span>Entrée ${esc(row.inputLufs)} LUFS</span><span>Sortie brute ${esc(row.outputLufs)} LUFS</span><span>Crête brute ${esc(row.peakDb)} dBFS</span></div>
      <div class="rating" role="group" aria-label="Votre avis sur ${esc(row.name)}">
        <button type="button" data-rating="garder" aria-pressed="false">Garder</button><button type="button" data-rating="revoir" aria-pressed="false">À revoir</button>
        <label>Commentaire <input type="text" data-comment maxlength="500" placeholder="Facultatif"></label>
      </div>
      <span class="paths" hidden data-dry="${esc(row.dry)}" data-wet="${esc(row.wet)}"></span>
    </article>`,
        )
        .join('\n');
    return `<!doctype html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Écoute des réglages d’usine · Converse</title><style>
:root{color-scheme:dark;--bg:#17191c;--panel:#22262b;--line:#393f47;--ink:#f2f4f7;--muted:#aeb6c1;--blue:#93cbea;--orange:#f0a451}*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,-apple-system,sans-serif}main{max-width:860px;margin:auto;padding:30px 20px 70px}h1{font-size:clamp(1.7rem,4vw,2.5rem);line-height:1.15;margin:0 0 10px}.intro{color:var(--muted);max-width:66ch;margin:0 0 24px}.player{position:sticky;top:0;z-index:2;background:#1d2126ed;border:1px solid var(--line);border-radius:12px;padding:14px 16px;margin-bottom:20px;backdrop-filter:blur(10px)}.now{font-weight:650;margin-bottom:9px}.controls{display:flex;align-items:center;gap:8px;flex-wrap:wrap}button{font:inherit;color:var(--ink);background:#30363d;border:1px solid #4b535d;border-radius:8px;padding:8px 13px;cursor:pointer}button:hover{border-color:var(--blue)}button:focus-visible,input:focus-visible{outline:2px solid var(--blue);outline-offset:2px}.ab button[aria-pressed=true]{background:#24426a;border-color:var(--blue)}audio{width:100%;height:34px;margin-top:8px}.card{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:18px;margin:14px 0;scroll-margin-top:155px}.card.active{border-color:var(--blue);box-shadow:0 0 0 1px var(--blue)}header{display:flex;gap:13px;align-items:center}h2{font-size:1.2rem;margin:0}.number{display:grid;place-items:center;width:42px;height:42px;border-radius:10px;background:#283a4f;color:var(--blue);font-weight:750}.source,.metrics{color:var(--muted);font-size:.9rem;margin:2px 0}.question{margin:14px 0}.metrics{display:flex;align-items:center;gap:14px;flex-wrap:wrap;border-top:1px solid var(--line);padding-top:10px}.rating{display:flex;align-items:center;gap:8px;flex-wrap:wrap;margin-top:14px}.rating button[aria-pressed=true]{background:#4b3320;border-color:var(--orange)}label{display:flex;align-items:center;gap:8px;color:var(--muted);margin-left:auto}input{font:inherit;color:var(--ink);background:#171a1e;border:1px solid var(--line);border-radius:7px;padding:8px;min-width:220px}.export{margin-top:16px;background:#2c3d30;border-color:#58775e}.hint{font-size:.88rem;color:var(--muted)}@media(max-width:520px){main{padding:22px 12px}.card{padding:14px}label{margin-left:0;flex-wrap:wrap}input{min-width:0;width:100%}.rating label{width:100%}}
</style></head><body><main><h1>Écoute des réglages d’usine</h1><p class="intro">Dix presets, ${rows.length} extraits. Lancez une écoute puis alternez entre A et B au même niveau. Les mesures indiquent les niveaux avant compensation. Exportez vos avis en fin de séance.</p>
<section class="player" aria-label="Lecteur"><div class="now" id="now">Choisissez un réglage</div><div class="controls"><button id="prev" type="button" aria-label="Réglage précédent">← Précédent</button><div class="ab" role="group" aria-label="Comparer les versions"><button type="button" data-side="dry" aria-pressed="true">A · Direct</button><button type="button" data-side="wet" aria-pressed="false">B · Rendu compensé</button></div><button id="next" type="button" aria-label="Réglage suivant">Suivant →</button></div><audio id="audio" controls preload="metadata"></audio></section>
${cards}<button class="export" id="export" type="button">Exporter les retours (.txt)</button> <span class="hint" id="status" aria-live="polite"></span></main>
<script>(${player.toString()})();</script></body></html>`;
}

function player() {
    const $ = (selector) => document.querySelector(selector);
    const cards = [...document.querySelectorAll('.card')];
    const audio = $('#audio');
    const storageKey = 'converse-cnvs50-' + cards.map((c) => c.querySelector('.source').textContent).join('|');
    const summary = () =>
        cards.map((c) => ({
            name: c.querySelector('h2').textContent,
            source: c.querySelector('.source').textContent,
            rating: c.querySelector('[data-rating][aria-pressed=true]')?.dataset.rating || '',
            comment: c.querySelector('input').value,
        }));
    function save() {
        try {
            localStorage.setItem(storageKey, JSON.stringify(summary()));
        } catch {
            $('#status').textContent = 'Exportez vos réponses avant de fermer la page.';
        }
    }
    let previous = [];
    try {
        previous = JSON.parse(localStorage.getItem(storageKey) || '[]');
    } catch {}
    let current = 0,
        side = 'wet';
    function select(index, next, play = false, keep = false) {
        const card = cards[index];
        if (!card) return;
        const t = keep ? audio.currentTime : 0;
        current = index;
        side = next;
        cards.forEach((c) => c.classList.toggle('active', c === card));
        $('#now').textContent =
            index +
            1 +
            ' / ' +
            cards.length +
            ' · ' +
            card.querySelector('h2').textContent +
            ' · ' +
            card.querySelector('.source').textContent;
        $('#prev').disabled = index === 0;
        $('#next').disabled = index === cards.length - 1;
        document
            .querySelectorAll('[data-side]')
            .forEach((b) => b.setAttribute('aria-pressed', String(b.dataset.side === side)));
        audio.src = card.querySelector('.paths').dataset[side];
        audio.currentTime = t;
        if (play)
            audio.play().catch((e) => {
                if (e.name !== 'AbortError') $('#status').textContent = 'Lecture impossible. Vérifiez le dossier wav.';
            });
    }
    cards.forEach((card, i) => {
        const input = card.querySelector('input');
        input.value = previous[i]?.comment || '';
        input.addEventListener('input', save);
        card.querySelector('[data-play]').onclick = () => select(i, 'wet', true);
        card.querySelectorAll('[data-rating]').forEach((b) => {
            b.setAttribute('aria-pressed', String(previous[i]?.rating === b.dataset.rating));
            b.onclick = () => {
                const toggle = b.getAttribute('aria-pressed') !== 'true';
                card.querySelectorAll('[data-rating]').forEach((x) =>
                    x.setAttribute('aria-pressed', String(x === b && toggle)),
                );
                save();
            };
        });
    });
    document.querySelectorAll('[data-side]').forEach(
        (b) =>
            (b.onclick = () => {
                if (b.dataset.side !== side) select(current, b.dataset.side, !audio.paused, true);
            }),
    );
    function move(step) {
        select(current + step, side, !audio.paused);
        cards[current].scrollIntoView({ block: 'nearest' });
    }
    $('#prev').onclick = () => move(-1);
    $('#next').onclick = () => move(1);
    $('#export').onclick = () => {
        const lines = summary().map((row, i) =>
            [i + 1 + '. ' + row.name + ' · ' + row.source, row.rating || 'Sans avis', row.comment].join('\n'),
        );
        const url = URL.createObjectURL(new Blob([lines.join('\n\n')], { type: 'text/plain;charset=utf-8' }));
        const link = document.createElement('a');
        link.href = url;
        link.download = 'retours-converse.txt';
        link.click();
        setTimeout(() => URL.revokeObjectURL(url), 2000);
        $('#status').textContent = 'Export lancé.';
    };
    select(0, 'wet');
}
