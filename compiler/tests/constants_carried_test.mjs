// Which of a game's constants an edit of it changes, as another build's match finds them (objects_constants.inc): a build names
// each in its layout with what it says of it, so a constant goes on as it was where the two names are the same.
// `node constants_carried_test.mjs <purrc> <game>`: the game is e2e/objects_constants_carried.purr
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawn } from 'node:child_process';

const purrc = resolve(process.argv[2]);
const game = readFileSync(process.argv[3], 'utf8').replace(/\r\n/g, '\n');
const work = mkdtempSync(join(tmpdir(), 'purr-constants-'));

let builds = 0;
async function build(text) {
    const folder = join(work, String(builds++));
    mkdirSync(folder);
    writeFileSync(join(folder, 'game.purr'), text);
    const run = spawn(purrc, [join(folder, 'game.purr'), '-o', folder, '--name', 'game', '--layout', '--no-line'],
        { windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
    let said = '';
    run.stdout.on('data', part => said += part);
    run.stderr.on('data', part => said += part);
    assert.equal(await new Promise(done => run.on('close', done)), 0, said);
    const c = readFileSync(join(folder, 'game.c'), 'utf8');
    const named = new Map([...c.matchAll(/\{"([\w.]+)#([0-9a-f]{16})", /g)].map(m => [m[1], m[2]]));
    const hash = /^    \.hash = (0x[0-9A-F]+)ull,$/m.exec(c);
    assert.ok(hash, 'the game says its hash');
    return { named, hash: hash[1] };
}

// [what's edited, the edits, the constants that are new by it, those that are gone]: all others go on. What a gone or a new one
// was before stays with the places that had it
const both = ['Item.drops', 'Item.gem'];
const shield = /^data Item Shield .*\n/m.exec(game)[0];
const edits = [
    ['a field of a component', [['bool poke;', 'bool poke; int more = 7;']], []],
    ['a function', [['hud.seen = hud.ruby.power', 'hud.seen = 0 + hud.ruby.power']], []],
    ['a constant', [['RUBY = Gem { power = 3 }', 'RUBY = Gem { power = 4 }']], ['CASE', 'Item.gem', 'RUBY']],
    ['a row', [['drops = [10, 30]', 'drops = [10, 31]']], ['Item.drops']],
    ['a row more', [['data Item Sword', 'data Item Axe { drops = [5] }\ndata Item Sword']], both],
    ['a row less', [[shield, ''], ['spare = Item.Shield.gem;', 'spare = Gem { power = 9 };'], ['Item.Shield.gem.power', '9']], both],
    ['the rows in another order', [[shield, ''], ['data Item Sword', `${shield}data Item Sword`]], both],
    ['the name of a row', [['Shield', 'Buckler']], both],
    ['the name of a constant', [['RUBY', 'GARNET']], ['CASE', 'GARNET', 'Item.gem'], ['RUBY']],
    ['a constant less', [['const List<Gem> ALL = [];\n', ''], ['all = ALL;', 'all = [];'], ['ALL.count', '0']], [], ['ALL']],
    ['the values of two, each the other\'s', [['RUBY = Gem { power = 3 }', 'RUBY = Gem { power = 20 }'],
        ['JADE = Gem { power = 20 }', 'JADE = Gem { power = 3 }']], ['BOTH', 'CASE', 'Item.gem', 'JADE', 'RUBY']],
    ['a type, a field with no default', [['struct Gem { int power; }', 'struct Gem { int power; int cut; }']], []],
    ['a type, a field with one', [['struct Gem { int power; }', 'struct Gem { int power; int cut = 2; }']],
        ['BOTH', 'CASE', 'Item.gem', 'JADE', 'RUBY']],
    ['the order they are in', [['const Gem RUBY = Gem { power = 3 };\n', ''], ['const Pair BOTH', 'const Gem RUBY = Gem { power = 3 };\nconst Pair BOTH']], []],
    ['others before them', [['const Gem RUBY', 'const Gem FIRST = Gem { power = 1 };\nconst List<Gem> SECOND = [FIRST, RUBY];\nconst Gem RUBY'],
        ['says.ruby = RUBY.power', 'says.ruby = SECOND[1].power']], ['FIRST', 'SECOND']],
    ['one of its own for one of another', [['CASE = [RUBY, JADE]', 'CASE = [RUBY, Gem { power = 20 }]']], ['CASE']],
    ['which comes first in one', [['CASE = [RUBY, JADE]', 'CASE = [JADE, RUBY]']], ['CASE']],
];

try {
    const first = await build(game);
    assert.deepEqual([...first.named.keys()].sort(), ['ALL', 'BOTH', 'CASE', 'Item.drops', 'Item.gem', 'JADE', 'RUBY']);
    await Promise.all(edits.map(async ([what, changes, want, gone = []]) => {
        let text = game;
        for (const [from, to] of changes) {
            const there = text.split(from).length - 1;
            assert.ok(/^\w+$/.test(from) ? there : there === 1, `${what}: '${from}' is there once, or is a name`);
            text = text.replaceAll(from, () => to);
        }
        const { named, hash } = await build(text);
        const changed = [...named].filter(([name, says]) => first.named.get(name) !== says).map(([name]) => name).sort();
        assert.deepEqual(changed, want, what);
        assert.deepEqual([...first.named.keys()].filter(name => !named.has(name)), gone, `${what}: gone`);
        if (want.length) assert.notEqual(hash, first.hash, `${what}: the game's hash`);
    }));
    console.log(`constants_carried: ${edits.length} edits`);
} finally {
    rmSync(work, { recursive: true, force: true });
}
