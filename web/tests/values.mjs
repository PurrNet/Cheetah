// The game's values on the page, by the schema's shapes (web/packages/cheetah/src/values.ts): every kind of one read out of
// a packet, written into a command's bytes and read back, and the ones refused, each with its sentence.
//
//   node web/tests/values.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { array, byte, char, color, ensureMockWindow, float3, grid, int, list, map, matrix, member, MockEmbed, optional, pageOver, rect, set, struct, text,
    TRANSFORM_TYPE } from './mock_embed.mjs';

ensureMockWindow();
const { Quat, Simulation, Vec2, Vec3 } = await import(new URL('../packages/cheetah/dist/index.js', import.meta.url).href);

let passed = 0;
async function test(name, body) {
    try {
        await body();
        passed++;
        console.log(`ok - ${name}`);
    } catch (error) {
        console.log(`FAILED - ${name}\n${error.stack ?? error}`);
        process.exitCode = 1;
    }
}

const game = { name: 'values', typesHash: 'values', runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
const entity = { type: 'Entity', kind: 'entity', dim: 0, size: 16 };
const player = { type: 'PlayerID', kind: 'player', dim: 0, size: 4 };
const long = { type: 'long', kind: 'long', dim: 1, size: 8 };
const float = { type: 'float', kind: 'float', dim: 1, size: 4 };
const double3 = { type: 'double3', kind: 'double', dim: 3, size: 24 };
const SIZES = { Crate: 16, 'int?': 8, Mood: 4, Grip: 1 };

/** The old words of a field of this kind, as the program says them beside its shape. */
const WORD = { char: 'plain', color: 'plain', rect: 'plain', matrix: 'plain', array: 'plain', player: 'plain', optional: 'struct', set: 'map' };

/** Fields one after another, each `[name, shape]`, and the bytes they take. */
function fieldsOf(all) {
    let at = 0;
    const fields = all.map(([name, is]) => {
        const size = is.size ?? SIZES[is.type];
        const field = { name, type: is.type, kind: WORD[is.kind] ?? is.kind, dim: is.dim || 1, ref: { Crate: 1, 'int?': 2 }[is.type] ?? -1, offset: at, size,
            element: is.kind === 'list' ? is.item.size ?? SIZES[is.item.type] : 0, is };
        at += (size + 7) & ~7;
        return field;
    });
    return { fields, size: at };
}

const VALUES = [
    ['tint', color, { r: 0.25, g: 0.5, b: 0.75, a: 1 }],
    ['area', rect, { x: 1, y: 2, width: 3, height: 4 }],
    ['turn', matrix(3), [1, 2, 3, 4, 5, 6, 7, 8, 9]],
    ['slots', array(int, 3), [7, -8, 9]],
    ['tints', map(int, color), new Map([[1, { r: 1, g: 0, b: 0, a: 1 }], [2, { r: 0, g: 1, b: 0, a: 0.5 }]])],
    ['palette', list(color), [{ r: 0, g: 0, b: 1, a: 1 }]],
    ['letter', char, 'é'],
    ['letters', set(char), new Set(['a', '😀'])],
    ['some', optional('int?', int), 12],
    ['none', optional('int?', int), null],
    ['deep', map(text, list(set(byte))), new Map([['one', [new Set([1, 2]), new Set()]], ['two', []]])],
    ['crates', map(member('Grip'), struct('Crate')), new Map([['Firm', { name: 'oak', at: 3 }]])],
    ['far', double3, { x: 0.1, y: 1e300, z: -3 }],
    ['big', long, 2n ** 62n],
    ['who', player, 4000000000],
];
const { fields, size } = fieldsOf(VALUES);
const schema = {
    typesHash: game.typesHash,
    enums: [{ name: 'Mood', size: 4, members: ['Calm', 'Cross'], values: [0, 1] }, { name: 'Grip', size: 1, members: ['Loose', 'Firm'], values: [0, 200] }],
    types: [
        TRANSFORM_TYPE, // 0
        { name: 'Crate', kind: 'struct', size: 16, ...fieldsOf([['name', text], ['at', int]]) }, // 1
        { name: 'int?', kind: 'struct', size: 8, fields: [
            { name: 'value', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
            { name: 'ok', type: 'bool', kind: 'bool', dim: 1, ref: -1, offset: 4, size: 1, element: 0 }] }, // 2
        { name: 'Shown', kind: 'component', size, fields }, // 3
        { name: 'Send', kind: 'command', size, fields }, // 4
        { name: 'Board', kind: 'component', size: 40, ...fieldsOf([['turns', int], ['tiles', grid(byte)]]) }, // 5
        { name: 'Take', kind: 'command', ...fieldsOf([['n', int], ['b', byte], ['at', float3], ['crate', struct('Crate')], ['all', list(struct('Crate'))],
            ['by', map(text, int)], ['mood', member('Mood')], ['x', float], ['big', long], ['tiles', grid(byte)], ['pair', array(int, 2)],
            ['who', entity], ['letter', char], ['name', text], ['tint', color], ['turn', matrix(4)]]) }, // 6
    ],
};

/** The match has the last command sent as its one component. A packet's text and lists are numbered as a command's are. */
function scene() {
    let sent = null;
    const embed = new MockEmbed({ schema, writeScene: w => {
        w.writeEntities(1);
        if (sent) {
            const tail = new DataView(sent.buffer, size), count = tail.getUint32(0, true);
            for (let i = 0; i < count; i++) {
                const at = tail.getUint32(4 + i * 8, true), from = size + 4 + count * 8 + at;
                assert.equal(at % 8, 0, 'each begins at a multiple of 8');
                w.internBytes(sent.slice(from, from + tail.getUint32(8 + i * 8, true)));
            }
            w.writeComponent(3, size, [0], (out, at) => sent.subarray(0, size).forEach((byte, i) => out.setUint8(at + i, byte)));
        }
        w.writeComponent(5, 40, [0], (v, at) => v.setInt32(at, 5, true));
    } });
    const page = embed.page();
    return Simulation.create(game, pageOver({ ...page.exports(), purr_page_command(type, _b, _c, _l, _m, at, length) {
        sent = new Uint8Array(page.memory().buffer).slice(at, at + length);
        return type === 4 || type === 6 ? 1 : 0;
    } }, page.frame), schema, {});
}

const component = name => ({ kind: 'component', name, game });
const command = name => ({ kind: 'command', name, game, perEntity: false, texts: {} });

await test('every kind of value the page is given is read as what it is, and sent as it was read', () => {
    const sim = scene();
    try {
        sim.send(command('Send'), Object.fromEntries(VALUES.map(([name, , value]) => [name, value])));
        sim.frame();
        const read = sim.get(sim.entities(component('Shown'))[0], component('Shown'));
        const wrong = [];
        for (const [name, , value] of VALUES) {
            const plain = v => v instanceof Map ? new Map([...v].map(([k, x]) => [k, plain(x)])) : v instanceof Set ? v
                : Array.isArray(v) ? v.map(plain) : v && typeof v === 'object' ? { ...v } : v;
            try { assert.deepEqual(plain(read[name]), value); } catch { wrong.push(`${name} is ${String(JSON.stringify(read[name]))}`); }
        }
        assert.deepEqual(wrong, []);
    } finally {
        sim.close();
    }
});

await test("a value the page isn't given is said where it's read, and the rest are read", () => {
    const sim = scene();
    try {
        sim.frame();
        const board = sim.get(sim.entities(component('Board'))[0], component('Board'));
        assert.equal(board.turns, 5);
        assert.deepEqual(Object.keys(board), ['turns']);
        assert.throws(() => board.tiles, { code: 'PWB0076', message: /^PWB0076: Board's tiles is a Grid2<byte>, which the page isn't given\. Keep what the page shows of it in a list or a map beside it, and read that\.$/ });
    } finally {
        sim.close();
    }
});

await test('a value that is wrong is refused, saying what is taken, where and what was given', () => {
    const sim = scene();
    const crate = { name: 'oak', at: 3 };
    try {
        sim.frame();
        for (const [values, message] of [
            [{ n: 2.5 }, 'takes a whole number for `n`, not 2.5'],
            [{ n: 2 ** 31 }, 'takes a whole number from -2147483648 to 2147483647 for `n`, not 2147483648'],
            [{ b: 256 }, 'takes a whole number from 0 to 255 for `b`, not 256'],
            [{ b: 'two' }, 'takes a whole number for `b`, not "two"'],
            [{ x: NaN }, 'takes a finite number for `x`, not NaN'],
            [{ at: { x: 1, y: 2 } }, 'takes a finite number for `at.z`, not undefined'],
            [{ at: 3 }, 'takes an object with x, y, z, like a THREE.Vector3 for `at`, not 3'],
            [{ crate: { name: 'oak' } }, 'was given no `crate.at`: a `Crate` needs each of its fields'],
            [{ all: [crate, { ...crate, at: 'x' }] }, 'takes a whole number for `all[1].at`, not "x"'],
            [{ by: new Map([['a', 1], ['b', null]]) }, "takes a whole number for `by[1]'s value`, not null"],
            [{ by: { a: 1 } }, 'takes a Map (`Map<string, int>`) for `by`, not an object'],
            [{ mood: 'Sad' }, 'takes one of "Calm", "Cross" for `mood`, not "Sad"'],
            [{ big: 3 }, 'takes a bigint for `big`, not 3'],
            [{ big: 2n ** 63n }, 'takes a bigint from -9223372036854775808 to 9223372036854775807 for `big`, not 9223372036854775808'],
            [{ tiles: [1] }, "takes a `Grid2<byte>` for `tiles`, which can't be given from here. Take a list, and fill the grid from it, in its place"],
            [{ pair: [1, 2, 3] }, 'takes an array of 2 (`int[2]`) for `pair`, not 3 values'],
            [{ who: 7 }, 'takes an entity from sim.entities or sim.get, or null for `who`, not 7'],
            [{ letter: 'ab' }, 'takes a string of one character for `letter`, not "ab"'],
            [{ name: 3 }, 'takes a string for `name`, not 3'],
            [{ turn: [1, 2] }, 'takes an array of 16 finite numbers, or a THREE.Matrix4 for `turn`, not an Array'],
        ]) {
            assert.throws(() => sim.send(command('Take'), values), { code: 'PWB0013', message: `PWB0013: Take ${message}` });
        }
        sim.send(command('Take'), { tint: { r: 1, g: 1, b: 1 }, turn: { elements: new Array(16).fill(0) }, crate, all: [], who: null }); // As three.js has them
    } finally {
        sim.close();
    }
});

// What engine/include/purr/math.h gives for the same floats: a page and the match have one number
await test("a vector's hash on the page is the match's", () => {
    assert.equal(new Vec2(3, -4.1).hash(), 747158784);
    assert.equal(new Vec3(1, 2.5, -3).hash(), 1976166288);
    assert.equal(new Vec3(0, 0, 0).hash(), 834198146);
    assert.equal(new Vec3(-0, 0, -0).hash(), 834198146);
    assert.equal(new Quat(0.1, -0.2, 0.3, 0.9).hash(), 566089535);
    assert.equal(new Vec2(NaN, 0).hash(), 916462596);
});

console.log(`${passed} passed`);
