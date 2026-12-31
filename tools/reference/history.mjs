// Which releases have what, for the docs' version picker: `releases` reads every release's API from its tag with the same
// readers as today's, and `dated` marks what isn't in all of them with the range of versions it is in. Nothing is kept
// from one run to the next but build/reference/releases, which a run makes again where it's missing.

import { execFile } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import { availableParallelism } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { promisify } from 'node:util';

const run = promisify(execFile);
const here = dirname(fileURLToPath(import.meta.url));
// The oldest version the docs' guides tell from newer ones. A reader who picked an older one is shown this one's API
const FIRST = '0.36.0';
const numbers = version => version.split('.').map(Number);
const older = (a, b) => { const [x, y] = [numbers(a), numbers(b)]; return x[0] - y[0] || x[1] - y[1] || x[2] - y[2]; };

/** The API of each release before `before` (of every one, without it), oldest first: `[{ version, engines }]`. */
export async function releases(root, before, folders) {
    const { stdout } = await run('git', ['tag', '--list', 'v*'], { cwd: root });
    const versions = stdout.split(/\r?\n/).map(t => /^v(\d+\.\d+\.\d+)$/.exec(t)?.[1]).filter(Boolean).sort(older).filter(v => older(v, FIRST) >= 0 && (!before || older(v, before) < 0));
    if (!versions.length) throw Error(`There is no release's tag from v${FIRST} on here: fetch them with git fetch --tags`);
    // What a reader made is of no use to another: a change to one reads every release again
    const files = [join(here, '../reference.mjs'), ...['', 'csharp'].flatMap(f => readdirSync(join(here, f), { withFileTypes: true }).filter(e => e.isFile() && !['history.mjs', 'map.mjs', 'pages.mjs'].includes(e.name)).map(e => join(here, f, e.name)))].sort();
    const readers = files.reduce((hash, f) => hash.update(readFileSync(f, 'utf8').replace(/\r\n/g, '\n')), createHash('sha256')).digest('hex').slice(0, 16);
    const all = join(root, 'build/reference/releases'), kept = join(all, readers), codes = join(root, 'build/reference/code');
    mkdirSync(kept, { recursive: true });
    for (const old of readdirSync(all)) if (old !== readers) rmSync(join(all, old), { recursive: true });
    mkdirSync(codes, { recursive: true });
    // The web packages of a release find what they import in today's node_modules
    const modules = join(codes, 'node_modules');
    if (!existsSync(modules)) symlinkSync(join(root, 'web/node_modules'), modules, 'junction');
    const read = async version => {
        const to = join(kept, `${version}.json`);
        if (existsSync(to)) return;
        const code = join(codes, version), index = join(codes, `${version}.index`), env = { ...process.env, GIT_INDEX_FILE: index };
        rmSync(code, { recursive: true, force: true });
        mkdirSync(code);
        const has = (await run('git', ['ls-tree', '-d', '--name-only', `v${version}`, ...folders], { cwd: root })).stdout.split(/\r?\n/).filter(Boolean);
        await run('git', ['--work-tree', code, 'checkout', `v${version}`, '--', ...has], { cwd: root, env, maxBuffer: 1 << 26 });
        const out = join(codes, `${version}.json`);
        await run(process.execPath, [join(here, '../reference.mjs'), '--json', out, '--code', code, '--built'], { cwd: root, maxBuffer: 1 << 26 });
        writeFileSync(to, JSON.stringify(Object.fromEntries(readdirSync(out).map(f => [f.replace('.json', ''), JSON.parse(readFileSync(join(out, f), 'utf8'))]))));
        for (const made of [code, index, out]) rmSync(made, { recursive: true, force: true });
    };
    const left = [...versions];
    await Promise.all(Array.from({ length: Math.min(4, Math.ceil(availableParallelism() / 2)) }, async () => { while (left.length) await read(left.shift()); }));
    unlinkSync(modules);
    return versions.map(version => ({ version, engines: JSON.parse(readFileSync(join(kept, `${version}.json`), 'utf8')) }));
}

/**
 * The types of `now` and those that `past`, the releases before it, had and it hasn't, each type and member with a
 * `range` where a version is without it. `version` is now's, or nothing for code that isn't released.
 */
export function dated(now, past, engine, version) {
    const all = [...past.map(p => p.engines[engine] ?? { types: [] }), now];
    const last = past.at(-1)?.version, names = [...past.map(p => p.version), version];
    const from = i => names[i] ? `>=${names[i]}` : `>${last}`, until = i => names[i] ? `<${names[i]}` : `<=${last}`;
    // The versions that have a thing, as [first, the first without it again]: of one that went and came back, since it came back
    const span = has => { let end = has.lastIndexOf(true) + 1, at = end; while (at > 0 && has[at - 1]) at--; return [at, end]; };
    const range = ([a, b], [low, high]) => {
        const lower = a > low, upper = b < high;
        return !lower && !upper ? null : !upper ? from(a) : !lower ? until(b) : names[b] ? `[${names[a]},${names[b]})` : names[a] === last ? `[${last}]` : `[${names[a]},${last}]`;
    };
    const idOf = t => `${t.package ?? ''} ${t.name.replace(/<.*>$/, g => '<'.repeat(g.split(',').length))}`, idOfMember = m => `${m.kind} ${m.static ? 'static ' : ''}${m.signature}`;
    const read = all.map(({ types }) => { const byId = new Map(); for (const t of types) byId.set(idOf(t), [...(byId.get(idOf(t)) ?? []), t]); return byId; });
    const made = [];
    for (const id of new Set(read.toReversed().flatMap(r => [...r.keys()]))) {
        const own = span(read.map(r => r.has(id))), type = read[own[1] - 1].get(id);
        // Today's, or the last there was, with its members and those it had before
        const sets = read.map(r => new Map((r.get(id) ?? []).flatMap(t => t.members).map(m => [idOfMember(m), m])));
        const dates = new Map([...new Set(sets.toReversed().flatMap(s => [...s.keys()]))].map(k => [k, span(sets.map(s => s.has(k)))]));
        const gone = [...dates].filter(([, [, end]]) => end < own[1] && end > own[0]).map(([k, [, end]]) => sets[end - 1].get(k));
        // What it does, where nothing said so then, or only "...an entity": today's of its name, the one most like it
        const alike = (a, b) => { let n = 0; while (n < a.length && a[n] === b[n]) n++; return n; };
        const said = m => m.summary && !m.summary.startsWith('...') ? m.summary : type.flatMap(t => t.members).filter(o => o.name === m.name && o.summary)
            .sort((a, b) => alike(b.signature, m.signature) - alike(a.signature, m.signature))[0]?.summary ?? m.summary;
        type.forEach((t, i) => made.push({
            ...t, range: range(own, [0, all.length]), gone: own[1] < all.length,
            members: [...t.members, ...(i ? [] : gone.map(m => ({ ...m, summary: said(m), gone: true })))].map(m => ({ ...m, range: range(dates.get(idOfMember(m)), own) })),
        }));
    }
    return { types: made };
}
