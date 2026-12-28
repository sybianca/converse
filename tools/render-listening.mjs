// SPDX-License-Identifier: AGPL-3.0-only
// Renders a listening set at matched loudness, with its blind page. The latest set by default.
//     node tools/render-listening.mjs [set] [build directory] [output directory]
// A set that compares with the previous engine needs CONVERSE_BEFORE: the directory of its converse-render.
import { execFile } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { promisify } from 'node:util';
import { latestSet, listeningSets } from './listening-sets.mjs';

const run = promisify(execFile);
const name = process.argv[2] ?? latestSet;
const set = listeningSets[name];
if (!set) {
    console.error(`unknown set "${name}": ${Object.keys(listeningSets).join(', ')}`);
    process.exit(1);
}
const build = resolve(process.argv[3] ?? 'build/release', 'tools');
const out = resolve(process.argv[4] ?? join('build/renders', name));
const exe = (tool) => join(build, tool + (process.platform === 'win32' ? '.exe' : ''));
const before = process.env.CONVERSE_BEFORE;
if (!before && set.groups.some((g) => g.items.some(([, , , options]) => options?.before))) {
    console.error('set CONVERSE_BEFORE to the tools directory of a build of the previous step (cnvs-13: commit 13f82ff, cnvs-13-bucket: 5d59476, cnvs-15-tape: 052f8d8)');
    process.exit(1);
}
const renderer = (options) => (options?.before ? join(resolve(before), 'converse-render' + (process.platform === 'win32' ? '.exe' : '')) : exe('converse-render'));
const kTargetLufs = '-20', kCeilingDbfs = '-1';

mkdirSync(join(out, 'raw'), { recursive: true });
const groups = set.groups.map((group) => {
    const prefix = group.name ? `${group.name}-${group.source}` : group.source;
    return { ...group, dry: `${prefix}-dry.wav`, files: group.items.map(([item]) => `${prefix}-${item}.wav`) };
});

const reports = await Promise.all(groups.map(async (group) => {
    const raw = (file) => join(out, 'raw', file);
    await run(exe('converse-sources'), [group.source, raw(group.dry), ...(group.seconds ? ['--seconds', String(group.seconds)] : [])]);
    await Promise.all(group.items.map(([, , settings, options], i) =>
        run(renderer(options), [raw(group.dry), raw(group.files[i]), ...group.base, ...settings, '--tempo', '120', '--tail', String(group.tail)])));
    // The dry source belongs to the group: it is the open reference, at the same loudness.
    const { stdout } = await run(exe('converse-match'), ['--target', kTargetLufs, '--ceiling', kCeilingDbfs,
        ...[group.dry, ...group.files].flatMap((file) => [raw(file), join(out, file)])]);
    return stdout.replaceAll(join(out, '/'), '');
}));

writeFileSync(join(out, 'manifest.json'), JSON.stringify({
    title: set.title,
    intro: set.intro,
    groups: groups.map((g) => ({
        title: g.title, question: g.question, reference: g.dry,
        items: g.items.map(([, label], i) => ({ label, file: g.files[i] })),
    })),
}, null, 2));
await run(process.execPath, ['tools/listening-page.mjs', join(out, 'manifest.json'), join(out, 'index.html')]);
console.log(reports.join('\n'));
