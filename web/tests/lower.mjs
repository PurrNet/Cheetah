// The TypeScript front end's tests: each folder of tests/lower is a project whose simulated
// TypeScript is lowered. One with expected.purr lowers to exactly that, with no problem, and purr builds it with no
// warning; one without expects the problems its `// expect: PTS0000` comments name (PURR, one purr says of what the
// lowering let through), each at its line, and no others.
// A folder's settings.json is what its vite.config would give purr(...).
// What purr bakes beside the game (an animator's controllers) is expected.purrbake, and what purr refuses of it is
// expected as the lowering's own problems are. expected.untested is each use of a reference purrc sees no test of, checked
// with --purrc.
//
//   node web/tests/lower.mjs --purr <an installed purr> [--update]
//   node web/tests/lower.mjs --purr <an installed purr> --shard <i>/<n>    every n-th folder from the i-th, for a machine of its own
//   node web/tests/lower.mjs --purrc build/sanitize/bin/purrc [--only <name>] [--update]

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Frontend, originAt, writeAssets } from '../packages/vite/dist/lower/index.js';
import { runPurr } from '../packages/vite/dist/output.js';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const purr = args.includes('--purr') ? resolve(args[args.indexOf('--purr') + 1]) : null;
const purrc = args.includes('--purrc') ? resolve(args[args.indexOf('--purrc') + 1]) : null;
const update = args.includes('--update');
const only = args.includes('--only') ? args[args.indexOf('--only') + 1] : null; // That folder alone, while it is being written
const [shard, shards] = (args.includes('--shard') ? args[args.indexOf('--shard') + 1] : '1/1').split('/').map(Number);
if (!(shard >= 1 && shard <= shards)) throw new Error('--shard is <i>/<n>, i from 1 to n');
const cases = join(web, 'tests', 'lower');
let failed = 0;
const fail = (what, detail) => {
    failed++;
    console.log(`FAILED: ${what}${detail ? `\n${detail}` : ''}`);
};

const BAKED = 'animators.purrbake';

/** The game as the plugin writes it for purr. */
function written(name, lowered) {
    const gen = join(web, 'tests', '.out', 'lower', name);
    mkdirSync(gen, { recursive: true });
    writeFileSync(join(gen, 'game.purr'), lowered.purr);
    writeFileSync(join(gen, 'game.purr.map'), lowered.map);
    writeAssets(gen, lowered);
    return gen;
}

for (const name of only ? [only] : readdirSync(cases).sort().filter((_, i) => i % shards === shard - 1)) {
    const folder = join(cases, name);
    const settings = join(folder, 'settings.json');
    const lowered = new Frontend(folder).lower({ title: name, ...(existsSync(settings) ? JSON.parse(readFileSync(settings, 'utf8')) : {}) });
    const expectedFile = join(folder, 'expected.purr');
    const said = lowered.problems.map(p => `${relative(folder, p.file).replace(/\\/g, '/')}:${p.line}: ${p.code} ${p.message}`);
    // (one purr refuses lowers with no problem)
    const refused = readdirSync(join(folder, 'src')).some(file => readFileSync(join(folder, 'src', file), 'utf8').search(/\/\/ expect: (PTS|PURR)/) >= 0);
    if (existsSync(expectedFile) || update && !lowered.problems.length && !refused) {
        if (lowered.problems.length) {
            fail(`${name} lowers with no problem`, said.join('\n'));
            continue;
        }
        const baked = lowered.assets.get(BAKED), bakedFile = join(folder, 'expected.purrbake');
        const bakedText = baked ? Buffer.from(baked).toString('utf8') : null;
        if (update) {
            writeFileSync(expectedFile, lowered.purr);
            if (baked) writeFileSync(bakedFile, bakedText);
            else rmSync(bakedFile, { force: true });
        }
        const expectedBake = existsSync(bakedFile) ? readFileSync(bakedFile, 'utf8').replace(/\r\n/g, '\n') : null;
        if (bakedText !== expectedBake) {
            const a = (expectedBake ?? '').split('\n'), b = (bakedText ?? '').split('\n');
            const at = a.findIndex((line, i) => line !== b[i]);
            fail(`${name} has purr bake expected.purrbake`, `first difference at line ${at + 1}:\n  expected: ${a[at]}\n  lowered:  ${b[at]}`);
        }
        const expected = readFileSync(expectedFile, 'utf8').replace(/\r\n/g, '\n');
        if (lowered.purr !== expected) {
            const a = expected.split('\n'), b = lowered.purr.split('\n');
            const at = a.findIndex((line, i) => line !== b[i]);
            fail(`${name} lowers to expected.purr`, `first difference at line ${at + 1}:\n  expected: ${a[at]}\n  lowered:  ${b[at]}\n` +
                '(node web/tests/lower.mjs --update writes what it lowers to)');
            continue;
        }
        if (name === 'input-guess') {
            // The simulation can be correct while raw decorators still break the browser bundle.
            const [file, bindings] = [...lowered.files].find(([path]) => path.endsWith('game.ts'));
            const aim = bindings.find(b => b.name === 'Aim');
            let page = readFileSync(file, 'utf8');
            for (const { start, end } of [...aim.blank].sort((a, b) => b.start - a.start))
                page = page.slice(0, start) + page.slice(end);
            if (/@(absolute|dontExtrapolate|accumulate)\b/.test(page) || page.includes('sample(') ||
                !['at = Vec3.zero', 'jump = false', 'move = 0', 'kick = Vec2.zero', 'dash = false'].every(field => page.includes(field)))
                fail('input fields keep their defaults without prediction decorators or sample', page);
        }
        if (name === 'taken-apart') {
            // The bundle cuts the file as it's written, not as the lowering reads it
            const [file, [, squad]] = [...lowered.files].find(([path]) => path.endsWith('squad.ts')), text = lowered.texts.get(file);
            const cut = squad.blank.map(({ start, end }) => text.slice(start, end)), kept = squad.shown.flatMap(s => [s.arrow, s.in]).map(({ start, end }) => text.slice(start, end));
            const starts = ['guns: Gun[]', 'aimed: Aimed', 'heavy: Item', 'total: f32', '@on(Events.Spawned) begin()', '@command drop({ id, weight }: Item, by: i32, sender?: Sender)'];
            if (text !== readFileSync(file, 'utf8') || !starts.every(s => cut.some(c => c.startsWith(s) && /[;}]$/.test(c))) || kept[0] !== '() => { [this.total].forEach(total => console.log(total)); }' || !kept[1].startsWith('@simulate aim({ move, fire }: Keys) {') || text[squad.end - 1] !== '}')
                fail('the bundle cuts taken-apart where it is written', [...cut, ...kept].join('\n---\n'));
            const at = lowered.map.split('\n').map(l => l.split('\t')).find(l => l[0] > 0 && text.split('\n')[l[2] - 1]?.includes('gun.weight += move * i'));
            if (at?.[3] !== '17') fail("a line's place is where it is written", String(at));
        }
        console.log(`ok: ${name} lowers to expected.purr`);
        // Every line knows the TypeScript it came from, past the settings and what is the lowering's own
        const lines = lowered.purr.split('\n');
        let own = false; // In a declaration the lowering wrote by itself, whose name says so (purrChunkKey, PurrPageCamera), or what it's asked of does (Gate_raise_on)
        const unplaced = lines.findIndex((line, i) => {
            const declares = line.startsWith('[') ? lines[i + 1] : line; // (an attribute is the next line's)
            if (/^[^\s{}/]/.test(declares)) own = /\bpurr\w*/i.test(declares.replace(/^event\(\w+\)/, '').split('(')[0]) || /^\S+ \w+_on\(\S+ purrOn\b/.test(line);
            return !own && line.trim() && !originAt(lowered.map, i + 1) && !/^(\/\/|settings|scene|\{|\}|title|tickRate|maxPlayers|rightHanded|yDown|meter)/.test(line.trim());
        });
        if (unplaced >= 0) fail(`${name}'s Purr lines know their TypeScript`, `line ${unplaced + 1}: ${lines[unplaced]}`);
        // ...and each function the TypeScript's name for it, where the TypeScript wrote it
        const named = new Set(lowered.map.split('\n').filter(l => l.startsWith('name\t')).map(l => l.split('\t')[1]));
        const unnamed = lines.findIndex((line, i) => {
            const its = /^\w.*\W(\w+)\([^()]*\)$/.exec(line.replace(/ given \(.*$/, ''))?.[1]; // The name before the last parentheses: `event(Hit hit) Tower_hit(...)`
            return its && originAt(lowered.map, i + 1) && !/^purr/i.test(its) && !named.has(its);
        });
        if (unnamed >= 0) fail(`${name}'s functions are called what the TypeScript calls them`, `line ${unnamed + 1}: ${lines[unnamed]}`);
        if (purrc) {
            const inputs = ['--schedule', join(written(name, lowered), 'game.purr')];
            if (baked) inputs.push(join(web, 'tests', '.out', 'lower', name, BAKED));
            const result = spawnSync(purrc, [...inputs, '--packages', resolve(web, '..', 'packages')], { encoding: 'utf8', timeout: 60000 });
            if (result.status !== 0 || /: (error|warning)\b/.test(result.stderr))
                fail(`purrc checks ${name} with no warning`, result.error?.message ?? result.stderr);
            const untestedFile = join(folder, 'expected.untested');
            if (result.status === 0 && existsSync(untestedFile)) {
                const { stdout } = spawnSync(purrc, ['--schedule-json', ...inputs.slice(1), '--packages', resolve(web, '..', 'packages')], { encoding: 'utf8', timeout: 60000 });
                const got = JSON.parse(stdout).untested.map(u => `${relative(folder, u.file).replace(/\\/g, '/')}:${u.line}: ${u.method}: ${u.message}\n`).join('');
                if (update) writeFileSync(untestedFile, got);
                const want = readFileSync(untestedFile, 'utf8').replace(/\r\n/g, '\n');
                if (got !== want) {
                    const a = want.split('\n'), b = got.split('\n'), at = a.findIndex((line, i) => line !== b[i]);
                    fail(`${name}'s untested uses are expected.untested`, `first difference at line ${at + 1}:\n  expected: ${a[at]}\n  got:      ${b[at]}`);
                }
            }
        }
        if (!purr) continue;
        const gen = written(name, lowered);
        const built = spawnSync(purr, ['web', gen, '-o', join(gen, 'out')], { encoding: 'utf8' });
        const output = built.stdout + built.stderr;
        if (built.status !== 0 || /: (error|warning)\b/.test(output)) {
            fail(`purr builds ${name}'s Purr with no warning`, output.split('\n').filter(l => /error|warning|^\s/.test(l)).join('\n'));
        } else {
            console.log(`ok: purr builds ${name}'s Purr with no warning`);
        }
        continue;
    }
    // A folder of refusals: the codes its comments expect, at their lines. What the lowering lets through, purr refuses
    const problems = [...lowered.problems];
    if (!problems.length && (purr || purrc)) {
        const gen = written(name, lowered);
        const from = join(gen, lowered.assets.has(BAKED) ? BAKED : 'game.purr');
        writeFileSync(join(gen, 'game.purr.map'), lowered.map);
        // From the project, as the plugin runs it: its places are said from there
        const { messages } = purrc
            ? await runPurr(purrc, ['--schedule', from, '--packages', resolve(web, '..', 'packages')], folder)
            : await runPurr(purr, from.endsWith(BAKED) ? ['bake', from] : ['schedule', gen], folder);
        for (const p of messages) {
            const code = p.code ?? 'PURR', message = p.words ?? p.text;
            problems.push({ file: p.file ?? folder, line: p.line ?? 0, code, message });
            said.push(`${relative(folder, p.file ?? folder).replace(/\\/g, '/')}:${p.line}: ${code} ${message}`);
        }
    } else if (!problems.length) {
        console.log(`not checked: ${name} is refused by purr itself; pass --purr or --purrc`);
        continue;
    }
    const expected = [];
    for (const file of readdirSync(join(folder, 'src'))) {
        readFileSync(join(folder, 'src', file), 'utf8').split(/\r?\n/).forEach((line, i) => {
            const m = /\/\/ expect: ((?:(?:PTS\d{4}|PURR) ?)+)/.exec(line);
            if (m) for (const code of m[1].trim().split(' ')) expected.push(`src/${file}:${i + 1}: ${code}`);
            const hint = /\/\/ expect: (PTS\d{4}|PURR) includes: (.+)/.exec(line);
            if (hint) {
                const at = `src/${file}:${i + 1}: ${hint[1]}`;
                const messages = said.filter(s => s.startsWith(at));
                if (!messages.some(s => s.includes(hint[2]))) fail(`${name}/${at} should suggest "${hint[2]}"`, messages.join('\n'));
            }
        });
    }
    for (const p of problems) {
        // A fix names something new: never `const x = x`
        const same = /\bconst (\w+) = \1\b(?![.(\[])/.exec(p.message);
        if (same) fail("a fix should not store a name in itself", p.message);
        if (p.code === "PTS0009" && (p.message.length > 150 || !/@simulate|@local/.test(p.message))) {
            fail("view errors should give a short fix", p.message);
        }
    }
    const got = problems.map(p => `${relative(folder, p.file).replace(/\\/g, '/')}:${p.line}: ${p.code}`);
    const missing = expected.filter(e => !got.includes(e));
    const extra = said.filter((s, i) => !expected.includes(got[i]));
    if (missing.length || extra.length) {
        fail(`${name}'s problems are the ones its comments expect`,
            (missing.length ? `missing:\n  ${missing.join('\n  ')}\n` : '') + (extra.length ? `not expected:\n  ${extra.join('\n  ')}` : ''));
    } else {
        console.log(`ok: ${name}'s ${expected.length} problems are where its comments expect them`);
        for (const s of said) console.log(`   ${s}`);
    }
}
console.log('PURR_CONFORMANCE ' + JSON.stringify({ scenario: 'C06_refusals_sourcemap', frontend: 'web', pass: failed === 0 }));
if (failed) {
    console.log(`${failed} failed`);
    process.exit(1);
}
console.log('passed');
