// A game of many kinds of entity: what purrc writes of them where a function a kind, or one of all of them, would be long.
// - Plain spawns of many kinds share one table-driven helper; non-plain spawns (text release on unloaded scenes)
//   split into a function per range of kinds in a build cut into parts, and stay in one function otherwise.
// - In a build cut into parts, a handler's cases in a dispatcher are a function of their own.
// - A row that copies many fields has one body for every kind, from two; a narrow one a body a kind, under sixteen.
// - What spawns a prefab in several places is written once.
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';

const purrc = resolve(process.argv[2]);
const work = mkdtempSync(join(tmpdir(), 'purr-kinds-'));
const KINDS = 70, TAGS = 7;

const FEW = 14; // ...of Narrow and of Wide, and Camp's root is one more of Narrow: under ROW_SHARE_FROM (16)
const range = n => [...Array(n).keys()];
const spawn = (first, kind) => `    Spawn(${[first, ...range(TAGS).filter(bit => kind >> bit & 1).map(bit => `Tag${bit} { }`)].join(', ')});\n`;
const source = `component Unit { int id; }
component Wide { ${range(12).map(i => `float3 v${i};`).join(' ')} }
component Narrow { ${range(8).map(i => `int n${i};`).join(' ')} }
${range(TAGS).map(bit => `component Tag${bit} { }`).join('\n')}
singleton Sum { int units; float wide; int narrow; }
scene Main { }

prefab Camp
{
    Unit { id = 100 };
    entity Tent { Unit { id = 101 }; Tag0 { }; }
    entity Fire { Unit { id = 102 }; Tag1 { }; }
}

event(EarlySpawned) Make(with Main)
{
${range(KINDS).map(kind => spawn(`Unit { id = ${kind} }`, kind)).join('')}${range(FEW).map(kind => spawn('Wide { }', kind) + spawn('Narrow { }', kind)).join('')}    Spawn(Camp);
}

event(EarlySpawned) Count(Unit unit, mut Sum sum)
{
    sum.units += unit.id;
    if (unit.id == 1) Spawn(Camp);
    if (unit.id == 2) Spawn(Camp);
    if (unit.id == 3) Spawn(Camp, Narrow { n0 = 1 }); // Its root is another kind, and what is below it isn't
}
event(EarlySpawned) Widen(Wide wide, mut Sum sum) { sum.wide += ${range(12).map(i => `wide.v${i}.x + wide.v${i}.y + wide.v${i}.z`).join(' + ')}; }
event(EarlySpawned) Narrowed(Narrow narrow, mut Sum sum) { sum.narrow += ${range(8).map(i => `narrow.n${i}`).join(' + ')}; }
`;

// The C, all its files after each other
const generate = (name, text, ...options) => {
    const dir = join(work, name), file = join(work, `${name}.purr`);
    mkdirSync(dir);
    writeFileSync(file, text);
    const run = spawnSync(purrc, [file, '-o', dir, '--name', 'game', ...options], { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
    assert.equal(run.status, 0, run.stdout + run.stderr);
    return readdirSync(dir).filter(f => f.endsWith('.c')).map(f => readFileSync(join(dir, f), 'utf8')).join('\n').replace(/^#line .*\r?\n/gm, '');
};
// A function's text, by its name: a part's `purr_split_` before it or not
const body = (c, name) => {
    const at = c.search(new RegExp(`^[^\\n;]*\\b(purr_split_)?${name}\\([^;{]*\\)\\s*\\n\\{`, 'm'));
    return at < 0 ? '' : c.slice(at, c.indexOf('\n}\n', at));
};
const count = (text, what) => text.split(what).length - 1;

const cases = text => count(text, '\n    case ');

try {
    const whole = generate('whole', source), parts = generate('parts', source, '--split-plumbing', '--split-code');
    for (const [name, c] of [['whole', whole], ['cut', parts]]) {
        const spawn = body(c, 'purr_apply_spawn');
        assert.ok(spawn.includes('purr_apply_spawn_plain(') && cases(spawn) === 0,
            `${name}: plain spawns of many kinds use the shared table-driven helper`);
        assert.ok(c.includes('purr_spawn_descs[PURR_ARCHETYPE_COUNT]'), `${name}: missing purr_spawn_descs table`);
    }
    // Non-plain spawns (text fields with scenes) still fall back to one function per 64-kind range when cut.
    const textSource = `component TextUnit { string label; }
${range(TAGS).map(bit => `component Tag${bit} { }`).join('\n')}
scene Main { }
event(EarlySpawned) Make(with Main)
{
${range(KINDS).map(kind => spawn(`TextUnit { label = "u${kind}" }`, kind)).join('')}}
`;
    const textWhole = generate('text_whole', textSource), textParts = generate('text_parts', textSource, '--split-plumbing', '--split-code');
    const flat = body(textWhole, 'purr_apply_spawn');
    assert.ok(cases(flat) >= KINDS && !flat.includes('purr_apply_spawn_'), 'a build that is not cut applies every text spawn in one function');
    const ranges = range(8).map(i => body(textParts, `purr_apply_spawn_${i}`)).filter(Boolean);
    assert.ok(ranges.length >= 2, `the text spawns of more than 64 kinds are applied by a function a range: ${ranges.length}`);
    for (const text of ranges) assert.ok(cases(text) <= 64, 'a range is 64 kinds at the most');
    assert.equal(ranges.reduce((n, text) => n + cases(text), 0), cases(flat), 'every text kind is in one of them');
    assert.equal(cases(body(textParts, 'purr_apply_spawn')), ranges.length, 'and each is reached');

    const dispatch = body(parts, 'purr_dispatch_EarlySpawned');
    assert.equal(cases(body(parts, 'purr_dispatch_to_Narrowed')), FEW + 1, 'a handler of many cases has a function of its own');
    assert.ok(dispatch.includes('purr_dispatch_to_Narrowed(purr_w, purr_target, purr_loc, purr_event'), 'called where the cases were');
    assert.ok(!whole.includes('purr_dispatch_to_'), 'and is in the dispatcher in a build that is not cut');
    assert.deepEqual([...whole.matchAll(/^ {4}\/\/ (Make|Count|Widen|Narrowed)$/gm)].map(m => m[1]),
        [...parts.matchAll(/^ {4}\/\/ (Make|Count|Widen|Narrowed)$/gm)].map(m => m[1]), 'the handlers run in the same order');

    const calls = (text, handler) => count(text, `purr_handler_${handler}(purr_w, purr_event`);
    for (const [name, c, wide] of [['whole', whole, FEW], ['cut', parts, 1]]) {
        assert.equal(calls(c, 'Narrowed'), FEW + 1, `${name}: under sixteen kinds, a narrow row has a body each`);
        assert.equal(calls(c, 'Widen'), wide, `${name}: a wide one has too, and one for them all in a build that is cut`);
        assert.equal(calls(c, 'Count'), 1, `${name}: from sixteen, any row has one`);
    }

    for (const [name, c] of [['whole', whole], ['cut', parts]]) {
        const made = [...c.matchAll(/^PURR_HELPER[^\n;]*\bpurr_prefab(\d+_\d+)\([^\n;]*\n\{/gm)].map(m => m[1]);
        const said = [...c.matchAll(/^[^\n;]*\b(?:purr_split_)?purr_prefab(\d+_\d+)\([^\n;]*\n\{/gm)].map(m => m[1]);
        assert.equal(new Set([...made, ...said]).size, 2, `${name}: four spawns of a prefab, one of them with its root changed, are two functions: ${said}`);
    }
    console.log('a game of many kinds is cut and shared as it should be');
} finally {
    rmSync(work, { recursive: true, force: true });
}
