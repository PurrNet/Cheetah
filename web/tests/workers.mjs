// A class's `@worker`s on the page: the call starts the game's worker with its values, the
// Promise is done in the frame the result comes back, before that frame's views, and a `@view async` isn't called again
// while it waits. Run against the mock of the page program's exports, so it needs no browser.
//
//   node web/tests/workers.mjs [part of a test's name]        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { Mesh, Scene } from 'three';
import { ensureMockWindow, MockEmbed, TRANSFORM_TYPE, WORK, float, float3, int, list, map, member, set as setOf, text } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();

const { Simulation, Simulated, PurrError, Vec3, Workers } = await import(new URL('../packages/cheetah/dist/index.js', import.meta.url).href);
const { bindSimulated } = await import(new URL('../packages/cheetah/dist/binding.js', import.meta.url).href);
const { Simulation: ThreeSimulation } = await import(new URL('../packages/three/dist/index.js', import.meta.url).href);

// What a view's rejection is reported with: an error nothing caught, heard here
const reported = [];
globalThis.reportError = error => { reported.push(error); };

const field = (name, type, kind, offset, size, more = {}) => ({ name, type, kind, dim: 1, ref: -1, offset, size, element: 0, ...more });
const work = (name, fields, size) => ({ name, kind: 'work', size, fields });

/** A game with one class, Terrain, and its workers: the schema as purrc writes an `[Embed] local worker`'s two types. */
function terrainGame(name) {
    const game = { name, typesHash: `hash-${name}`, runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
    const types = [
        TRANSFORM_TYPE, // 0
        { name: 'Terrain', kind: 'component', size: 4, fields: [field('seed', 'int', 'int', 0, 4)] }, // 1
        work('Terrain_buildHeights.inputs', [field('seed', 'int', 'int', 0, 4), field('size', 'int', 'int', 4, 4)], 8), // 2
        work('Terrain_buildHeights.result', [field('value', 'List<float>', 'list', 0, 8, { element: 4, is: list(float) })], 8), // 3
        work('Terrain_describe.inputs', [field('name', 'string', 'text', 0, 8), field('biome', 'Biome', 'enum', 8, 4),
                                         field('at', 'float3', 'float', 12, 12, { dim: 3 })], 24), // 4
        work('Terrain_describe.result', [field('value', 'string', 'text', 0, 8)], 8), // 5
        work('Terrain_count.inputs', [field('names', 'List<string>', 'list', 0, 8, { element: 8, is: list(text) }),
                                      field('weights', 'Map<string, float>', 'map', 8, 32, { is: map(text, float) }),
                                      field('skip', 'Set<int>', 'map', 40, 32, { is: setOf(int) }),
                                      field('points', 'List<float3>', 'list', 72, 8, { element: 12, is: list(float3) })], 80), // 6
        work('Terrain_count.result', [field('value', 'Map<string, int>', 'map', 0, 32, { is: map(text, int) })], 32), // 7
        work('Terrain_nothing.result', [field('value', 'bool', 'bool', 0, 1)], 1), // 8
        // The structs a game's own TypeScript declares, and the worker that takes and returns them
        { name: 'ChunkInput', kind: 'struct', size: 8, fields: [field('seed', 'int', 'int', 0, 4), field('size', 'int', 'int', 4, 4)] }, // 9
        { name: 'Corner', kind: 'struct', size: 20, fields: [field('at', 'float3', 'float', 0, 12, { dim: 3 }),
                                                             field('name', 'string', 'text', 12, 8)] }, // 10
        { name: 'ChunkMesh', kind: 'struct', size: 32, fields: [
            field('vertices', 'List<float3>', 'list', 0, 8, { element: 12, is: list(float3) }), field('triangles', 'List<int>', 'list', 8, 8, { element: 4, is: list(int) }),
            field('from', 'ChunkInput', 'struct', 16, 8, { ref: 9 }),
            field('corners', 'List<Corner>', 'list', 24, 8, { element: 20, ref: 10 })] }, // 11
        work('Terrain_buildMesh.inputs', [field('input_', 'ChunkInput', 'struct', 0, 8, { ref: 9 }),
                                          field('more', 'List<ChunkInput>', 'list', 8, 8, { element: 8, ref: 9 })], 16), // 12
        work('Terrain_buildMesh.result', [field('value', 'ChunkMesh', 'struct', 0, 32, { ref: 11 })], 32), // 13
        // Enums kept in a byte and in two
        work('Terrain_hold.inputs', [field('grips', 'Map<Grip, int>', 'map', 0, 32, { is: map(member('Grip'), int) }), field('reach', 'Reach', 'enum', 32, 2)], 40), // 14
        work('Terrain_hold.result', [field('value', 'Map<Grip, Reach>', 'map', 0, 32, { is: map(member('Grip'), member('Reach')) })], 32), // 15
    ];
    const schema = {
        typesHash: game.typesHash, types, enums: [
            { name: 'Biome', size: 4, members: ['Plains', 'Hills', 'Peaks'], values: [0, 1, 2] },
            { name: 'Grip', size: 1, members: ['Loose', 'Firm'], values: [0, 200] },
            { name: 'Reach', size: 2, members: ['Near', 'Far'], values: [0, 40000] },
        ],
        workers: [
            { name: 'Terrain_buildHeights', inputs: 2, result: 3 },
            { name: 'Terrain_describe', inputs: 4, result: 5 },
            { name: 'Terrain_count', inputs: 6, result: 7 },
            { name: 'Terrain_nothing', inputs: -1, result: 8 },
            { name: 'Terrain_buildMesh', inputs: 12, result: 13 },
            { name: 'Terrain_hold', inputs: 14, result: 15 },
        ],
    };
    const info = {
        name: 'Terrain', game, component: { kind: 'component', name: 'Terrain', game }, statics: null,
        fields: { seed: 'seed' }, staticFields: {}, commands: {}, views: [], heard: [], shown: [],
        // As @purrnet/vite's build writes them: the method, the worker's name in the game, its values in order
        workers: [
            { method: 'buildHeights', worker: 'Terrain_buildHeights', values: { seed: 'seed', size: 'size' } },
            { method: 'describe', worker: 'Terrain_describe', values: { name: 'name', biome: 'biome', at: 'at' } },
            { method: 'count', worker: 'Terrain_count', values: { names: 'names', weights: 'weights', skip: 'skip', points: 'points' } },
            { method: 'nothing', worker: 'Terrain_nothing', values: {} },
            { method: 'buildMesh', worker: 'Terrain_buildMesh', values: { input: 'input_', more: 'more' } },
            { method: 'hold', worker: 'Terrain_hold', values: { grips: 'grips', reach: 'reach' } },
        ],
    };
    return { game, schema, info };
}

/** The embed with `entities` terrains in its frames. */
function embedOf(schema, entities = 1) {
    return new MockEmbed({
        schema,
        writeScene: w => {
            w.writeEntities(entities);
            const rows = Array.from({ length: entities }, (_, i) => i);
            w.writeComponent(0, 40, rows, (v, at) => { v.setFloat32(at + 28, 1, true); });
            w.writeComponent(1, 4, rows, (v, at, row) => { v.setInt32(at, 7 + row, true); });
        },
    });
}

/** A list of floats as a result's packet has it. */
const floats = (embed, number, values) => embed.finishWork(number, w => {
    const bytes = new Uint8Array(new Float32Array(values).buffer);
    const handle = values.length ? w.internBytes(bytes) : 0;
    w.writeSingleton(3, 8, (v, at) => { v.setUint32(at, handle, true); });
});

/** What a tail entry `handle` of a work's inputs holds, as purr_embed_said_bytes reads it past the `size` bytes of the value. */
function said(inputs, size, handle) {
    const view = new DataView(inputs.buffer, inputs.byteOffset + size);
    const count = view.getUint32(0, true);
    assert.ok(handle >= 1 && handle <= count, `entry ${handle} of ${count}`);
    const offset = view.getUint32(4 + (handle - 1) * 8, true), length = view.getUint32(8 + (handle - 1) * 8, true);
    return inputs.subarray(size + 4 + count * 8 + offset, size + 4 + count * 8 + offset + length);
}

const settled = async promise => promise.then(value => ({ value }), error => ({ error }));
const turn = () => new Promise(resolve => setImmediate(resolve)); // Every continuation that's ready has run

let passed = 0;
const only = process.argv[2];
async function test(name, body) {
    if (only && !name.includes(only)) return;
    try {
        await body();
        passed++;
        console.log(`ok - ${name}`);
    } catch (error) {
        console.log(`FAILED - ${name}\n${error.stack ?? error}`);
        process.exitCode = 1;
    }
}

try {
    await test("the build's binding of a class names its workers and its views that wait, and leaves a worker's body out", async () => {
        const { Frontend } = await import(new URL('../packages/vite/dist/lower/index.js', import.meta.url).href);
        const folder = fileURLToPath(new URL('./lower/workers', import.meta.url));
        const lowered = new Frontend(folder).lower({ title: 'workers' });
        assert.deepEqual(lowered.problems, []);
        const [file, bindings] = [...lowered.files].find(([name]) => name.endsWith('terrain.ts'));
        const terrain = bindings.find(b => b.name === 'Terrain');
        assert.deepEqual(terrain.workers, [
            { method: 'buildHeights', worker: 'Terrain_buildHeights', values: { seed: 'seed', size: 'size' } },
            { method: 'describe', worker: 'Terrain_describe', values: { name: 'name', biome: 'biome', at: 'at' } },
            { method: 'count', worker: 'Terrain_count', values: { names: 'names', weights: 'weights', skip: 'skip', points: 'points' } },
            { method: 'nothing', worker: 'Terrain_nothing', values: {} },
            // A worker's own priority, where it isn't the normal one
            { method: 'countTrees', worker: 'Terrain_countTrees', values: { seed: 'seed' }, priority: 'background' },
            { method: 'nearest', worker: 'Terrain_nearest', values: { points: 'points', to: 'to' }, priority: 'urgent' },
            { method: 'plain', worker: 'Terrain_plain', values: { seed: 'seed' } },
            // A value named as a word of the game's has the game's name for it
            { method: 'buildMesh', worker: 'Terrain_buildMesh', values: { input: 'input', more: 'more' } },
            { method: 'inputOf', worker: 'Terrain_inputOf', values: { seed: 'seed' } },
        ]);
        assert.deepEqual(terrain.waits, ['show', 'showMesh']);
        assert.deepEqual(terrain.staticViews, [{ method: 'all', components: ['Terrain'], waits: true }]);
        // The structs the file's types declare are the game's, with their fields' own names
        assert.match(lowered.purr, /struct ChunkInput\n\{\n    int seed;\n    int size;\n\}/);
        assert.match(lowered.purr, /struct ChunkMesh\n\{\n    List<float3> vertices;\n    List<int> triangles;\n    ChunkInput from;/);
        assert.match(lowered.purr, /local worker ChunkMesh Terrain_buildMesh\(ChunkInput input, List<ChunkInput> more\)/);
        // What the bundle keeps of the file: the views, and no worker's body (the game has it)
        let kept = readFileSync(file, 'utf8');
        for (const { start, end } of [...terrain.blank].sort((a, b) => b.start - a.start)) kept = kept.slice(0, start) + kept.slice(end);
        assert.ok(!kept.includes('buildHeights(seed'), 'the worker is left out');
        assert.ok(!kept.includes('heights.push'));
        assert.ok(kept.includes('async show()') && kept.includes('await Terrain.buildHeights(from, 32)'), 'the view that awaits it stays');
        assert.ok(!kept.includes('mesh.corners.push') && !kept.includes('input.size'), "the struct worker's body and its helper's are left out");
        assert.ok(kept.includes('Workers.start(Terrain.buildMesh, { priority: "urgent" }, { seed: this.seed, size: 8 }'),
            'the view that starts a task stays');
        assert.ok(kept.includes('export type ChunkInput = { seed: i32; size: i32 };'), "the page keeps the struct's type, for its own code");
    });

    await test('a worker without a compiled binding asks for a rebuild', async () => {
        const { info } = terrainGame('workers-none');
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        const { error } = await settled(Terrain.buildHeights(1, 32));
        assert.ok(error instanceof PurrError);
        assert.equal(error.code, 'PWB0018');
        assert.match(error.message, /Terrain\.buildHeights needs a compiled worker.*Rebuild/);
    });

    await test('a call starts the worker with its values, and is done in the frame its result comes back, before views', async () => {
        const { game, schema, info } = terrainGame('workers-start');
        const order = [];
        class Terrain extends Simulated {
            static each(terrain) { order.push(`view ${terrain.seed}`); }
        }
        bindSimulated(Terrain, { ...info, staticViews: [{ method: 'each', components: ['Terrain'] }] });
        const embed = embedOf(schema);
        embed.workHigh = 5; // Both halves of a work's number are kept
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            assert.equal(embed.workNextCalls, 0, 'a frame with nothing awaited asks the game nothing of work');
            const promise = Terrain.buildHeights(9, 32);
            assert.ok(promise instanceof Promise);
            promise.then(heights => order.push(`heights ${heights.length}`));
            assert.equal(embed.workCalls, 1);
            const [started] = embed.pendingWork;
            assert.equal(started.worker, 0);
            assert.equal(started.priority, 0, 'normal, where neither the worker nor the call says one');
            assert.deepEqual([...new Int32Array(started.inputs.buffer, 0, 2)], [9, 32]);
            assert.equal(started.inputs.length, 8, 'plain values have nothing after them');

            // Pending: the frames ask what stopped, hear nothing, and nothing is settled
            sim.frame();
            sim.frame();
            await turn();
            assert.equal(embed.workNextCalls, 2);
            assert.equal(embed.workResultCalls, 0);
            assert.deepEqual(order.filter(o => o.startsWith('heights')), []);

            // Done: read where the game has it, then ended; what awaits it goes on once the frame's work is over
            order.length = 0;
            floats(embed, started.number, [0.5, 1.5, -2]);
            sim.frame();
            assert.deepEqual(order, ['view 7'], 'a continuation runs after the frame, as JavaScript runs them');
            await turn();
            assert.deepEqual(order, ['view 7', 'heights 3']);
            const heights = await promise;
            assert.deepEqual(heights, [0.5, 1.5, -2]);
            assert.ok(!Object.isFrozen(heights), "what a worker made is the page's own copy");
            assert.equal(embed.workEndCalls, 1);
            assert.equal(embed.works.size, 0);

            // Nothing awaited again: the next frames ask nothing
            const asked = embed.workNextCalls;
            sim.frame();
            sim.frame();
            assert.equal(embed.workNextCalls, asked);
        } finally {
            sim.close();
        }
    });

    await test('an enum kept in one byte or two goes in and comes back as wide as it is, in a Map too', async () => {
        const { game, schema, info } = terrainGame('workers-enums');
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        const embed = embedOf(schema);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const held = Terrain.hold(new Map([[200, 5], [0, -6]]), 40000);
            const [work] = embed.pendingWork;
            const view = new DataView(work.inputs.buffer);
            assert.equal(view.getUint16(32, true), 40000);
            const grips = said(work.inputs, 40, view.getUint32(0, true));
            const gv = new DataView(grips.buffer, grips.byteOffset, grips.length);
            assert.equal(grips.length, 8 + 8 + 8, 'two keys of a byte, to 8 bytes, then the values');
            assert.deepEqual([gv.getUint32(0, true), gv.getUint8(8), gv.getUint8(9), gv.getInt32(16, true), gv.getInt32(20, true)], [2, 200, 0, 5, -6]);
            embed.finishWork(work.number, w => {
                const entry = new Uint8Array(8 + 8 + 4), e = new DataView(entry.buffer);
                e.setUint32(0, 2, true);
                e.setUint8(8, 0);
                e.setUint8(9, 200);
                e.setUint16(16, 40000, true);
                e.setUint16(18, 0, true);
                const handle = w.internBytes(entry);
                w.writeSingleton(15, 32, (v, at) => { v.setUint32(at, handle, true); });
            });
            sim.frame();
            assert.deepEqual(await held, new Map([[0, 40000], [200, 0]]));
        } finally {
            sim.close();
        }
    });

    await test('text, an enum, a vector, lists, a Map and a Set go in as the game lays them out, and text and a Map come back', async () => {
        const { game, schema, info } = terrainGame('workers-values');
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        const embed = embedOf(schema);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const described = Terrain.describe('piece é', 2, new Vec3(1, 2, 3));
            const counted = Terrain.count(['a', 'bb', ''], new Map([['a', 1.5], ['bb', 2]]), new Set([4, 9]), [new Vec3(1, 2, 3), new Vec3(4, 5, 6)]);
            const nothing = Terrain.nothing();
            const [first, second, third] = embed.pendingWork;

            // describe(name, biome, at): the text after the value, the enum's number, the vector's three floats
            const view = new DataView(first.inputs.buffer);
            assert.equal(new TextDecoder().decode(said(first.inputs, 24, view.getUint32(0, true))), 'piece é');
            assert.equal(view.getInt32(8, true), 2);
            assert.deepEqual([view.getFloat32(12, true), view.getFloat32(16, true), view.getFloat32(20, true)], [1, 2, 3]);

            // count(names, weights, skip, points)
            const cv = new DataView(second.inputs.buffer);
            const names = said(second.inputs, 80, cv.getUint32(0, true));
            assert.equal(names.length, 24, 'three strings, 8 bytes each');
            const nameAt = i => new DataView(names.buffer, names.byteOffset).getUint32(i * 8, true);
            assert.equal(new TextDecoder().decode(said(second.inputs, 80, nameAt(0))), 'a');
            assert.equal(new TextDecoder().decode(said(second.inputs, 80, nameAt(1))), 'bb');
            assert.equal(nameAt(2), 0, 'empty text has no entry');
            // A map: its count, 0, its keys side by side (to 8 bytes), then its values
            const weights = said(second.inputs, 80, cv.getUint32(8, true));
            const wv = new DataView(weights.buffer, weights.byteOffset, weights.length);
            assert.equal(wv.getUint32(0, true), 2);
            assert.equal(wv.getUint32(4, true), 0);
            assert.equal(weights.length, 8 + 16 + 8);
            assert.equal(new TextDecoder().decode(said(second.inputs, 80, wv.getUint32(8, true))), 'a');
            assert.equal(new TextDecoder().decode(said(second.inputs, 80, wv.getUint32(16, true))), 'bb');
            assert.deepEqual([wv.getFloat32(24, true), wv.getFloat32(28, true)], [1.5, 2]);
            // A set: its keys alone
            const skip = said(second.inputs, 80, cv.getUint32(40, true));
            const sv = new DataView(skip.buffer, skip.byteOffset, skip.length);
            assert.deepEqual([sv.getUint32(0, true), sv.getInt32(8, true), sv.getInt32(12, true)], [2, 4, 9]);
            const points = said(second.inputs, 80, cv.getUint32(72, true));
            assert.deepEqual([...new Float32Array(points.slice().buffer)], [1, 2, 3, 4, 5, 6]);
            assert.equal(third.inputs.length, 0, 'a worker that takes nothing is given no bytes');

            // Results: text, a Map of text to int, a bool. All three in one frame, each read before it's ended
            embed.finishWork(first.number, w => {
                const handle = w.internString('piece é: 8.0 at 1');
                w.writeSingleton(5, 8, (v, at) => { v.setUint32(at, handle, true); });
            });
            embed.finishWork(second.number, w => {
                const a = w.internString('a'), bb = w.internString('bb');
                const entry = new Uint8Array(8 + 16 + 8);
                const e = new DataView(entry.buffer);
                e.setUint32(0, 2, true);
                e.setUint32(8, a, true);
                e.setUint32(16, bb, true);
                e.setInt32(24, 3, true);
                e.setInt32(28, 4, true);
                const handle = w.internBytes(entry);
                w.writeSingleton(7, 32, (v, at) => { v.setUint32(at, handle, true); });
            });
            embed.finishWork(third.number, w => { w.writeSingleton(8, 1, (v, at) => { v.setUint8(at, 1); }); });
            sim.frame();
            assert.equal(await described, 'piece é: 8.0 at 1');
            assert.deepEqual(await counted, new Map([['a', 3], ['bb', 4]]));
            assert.equal(await nothing, true);
            assert.equal(embed.workEndCalls, 3);
        } finally {
            sim.close();
        }
    });

    await test('a struct and a list of structs go in as the game lays them out, and a struct of lists comes back as plain objects', async () => {
        const { game, schema, info } = terrainGame('workers-structs');
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        const embed = embedOf(schema);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const plain = Terrain.buildMesh({ seed: 7, size: 2 }, []);
            const task = Workers.start(Terrain.buildMesh, { priority: 'urgent' }, { seed: 9, size: 4 }, [{ seed: 1, size: 2 }, { seed: 3, size: 5 }]);
            const [first, second] = embed.pendingWork;
            assert.equal(first.worker, 4, 'the fifth worker of the schema');
            assert.equal(second.priority, 1);

            // buildMesh(input, more): the struct's fields in place, the list's structs side by side after the value
            const a = new DataView(first.inputs.buffer);
            assert.deepEqual([a.getInt32(0, true), a.getInt32(4, true), a.getUint32(8, true)], [7, 2, 0], 'an empty list has no entry');
            const b = new DataView(second.inputs.buffer);
            assert.deepEqual([b.getInt32(0, true), b.getInt32(4, true)], [9, 4]);
            const more = said(second.inputs, 16, b.getUint32(8, true));
            assert.deepEqual([...new Int32Array(more.slice().buffer)], [1, 2, 3, 5]);

            // The result: lists of vectors and numbers, a struct inside, and a list of structs that hold text
            embed.finishWork(second.number, w => {
                const vertices = w.internBytes(new Uint8Array(new Float32Array([0, 1, 0, 1, 2, 0]).buffer));
                const triangles = w.internBytes(new Uint8Array(new Int32Array([0, 1, 4]).buffer));
                const origin = w.internString('origin'), far = w.internString('far');
                const corners = new Uint8Array(40);
                const c = new DataView(corners.buffer);
                c.setUint32(12, origin, true);
                [4, 0, 4].forEach((value, i) => c.setFloat32(20 + i * 4, value, true));
                c.setUint32(32, far, true);
                const cornersAt = w.internBytes(corners);
                w.writeSingleton(13, 32, (v, at) => {
                    v.setUint32(at, vertices, true);
                    v.setUint32(at + 8, triangles, true);
                    v.setInt32(at + 16, 9, true);
                    v.setInt32(at + 20, 2, true);
                    v.setUint32(at + 24, cornersAt, true);
                });
            });
            embed.finishWork(first.number, w => {
                w.writeSingleton(13, 32, (v, at) => { for (let i = 0; i < 32; i += 4) v.setUint32(at + i, 0, true); });
            });
            sim.frame();
            const made = await task;
            assert.deepEqual(made.vertices.map(v => [v.x, v.y, v.z]), [[0, 1, 0], [1, 2, 0]]);
            assert.ok(made.vertices[0] instanceof Vec3);
            assert.deepEqual([...made.triangles], [0, 1, 4]);
            assert.deepEqual(made.from, { seed: 9, size: 2 });
            assert.deepEqual(made.corners.map(corner => [corner.name, corner.at.x, corner.at.z]), [['origin', 0, 0], ['far', 4, 4]]);
            assert.deepEqual(Object.keys(made), ['vertices', 'triangles', 'from', 'corners'], 'a plain object of the struct\'s fields');
            // One the game left empty: its lists are empty arrays, its struct is there
            const empty = await plain;
            assert.deepEqual([empty.vertices.length, empty.triangles.length, empty.corners.length], [0, 0, 0]);
            assert.deepEqual(empty.from, { seed: 0, size: 0 });

            // What isn't the struct's shape says which value and which field
            const notObject = await settled(Terrain.buildMesh(7, []));
            assert.equal(notObject.error.code, 'PWB0013');
            assert.match(notObject.error.message, /^PWB0013: Terrain\.buildMesh takes an object \(`ChunkInput`\) for `input`, not 7$/);
            const field = await settled(Terrain.buildMesh({ seed: 'seven', size: 2 }, []));
            assert.match(field.error.message, /^PWB0013: Terrain\.buildMesh takes a whole number for `input\.seed`, not "seven"$/);
            const item = await settled(Terrain.buildMesh({ seed: 1, size: 2 }, [{ seed: 1, size: 2 }, { seed: 1, size: 'big' }]));
            assert.match(item.error.message, /^PWB0013: Terrain\.buildMesh takes a whole number for `more\[1\]\.size`, not "big"$/);
            assert.equal(embed.workCalls, 2);
        } finally {
            sim.close();
        }
    });

    await test('values that are wrong reject before anything is started, saying which', async () => {
        const { game, schema, info } = terrainGame('workers-wrong');
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        const embed = embedOf(schema);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const missing = await settled(Terrain.buildHeights(1));
            assert.equal(missing.error.code, 'PWB0013');
            assert.match(missing.error.message, /Terrain\.buildHeights needs size\. It takes seed, size\./);
            const extra = await settled(Terrain.buildHeights(1, 2, 3));
            assert.match(extra.error.message, /takes seed, size, not 3 values/);
            const wrong = await settled(Terrain.buildHeights('one', 2));
            assert.equal(wrong.error.code, 'PWB0013');
            assert.match(wrong.error.message, /^PWB0013: Terrain\.buildHeights takes a whole number for `seed`, not "one"$/);
            const map = await settled(Terrain.count([], { a: 1 }, new Set(), []));
            assert.match(map.error.message, /^PWB0013: Terrain\.count takes a Map \(`Map<string, float>`\) for `weights`, not an object$/);
            assert.equal(embed.workCalls, 0);
        } finally {
            sim.close();
        }
    });

    await test('refused inputs and a game without the worker say the bundle and the game were built from different code', async () => {
        const { game, schema, info } = terrainGame('workers-refused');
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        // The running game has only the first worker, and no page exports for work at all in the second simulation
        const older = { ...schema, workers: schema.workers.slice(0, 1) };
        const embed = embedOf(older);
        const sim = Simulation.create(game, embed.page(), older, {});
        try {
            sim.frame();
            const absent = await settled(Terrain.nothing());
            assert.equal(absent.error.code, 'PWB0018');
            assert.match(absent.error.message, /the running game has no worker Terrain_nothing\..*built from different code\. Build the game again/);
            const promise = Terrain.buildHeights(1, 2);
            embed.refuseWork(embed.pendingWork[0].number);
            sim.frame();
            const refused = await settled(promise);
            assert.equal(refused.error.code, 'PWB0018');
            assert.equal(refused.error.message, "PWB0018: Terrain.buildHeights has no result: its values aren't what the running game's worker takes. Build the game again.");
            assert.equal(embed.works.size, 0, 'refused work is ended too');
        } finally {
            sim.close();
        }
        const bare = embedOf(schema);
        bare.exposeWork = false;
        const second = Simulation.create(game, bare.page(), schema, {});
        try {
            second.frame();
            const none = await settled(Terrain.buildHeights(1, 2));
            assert.equal(none.error.code, 'PWB0018');
        } finally {
            second.close();
        }
    });

    await test('a reloaded program starts pending work again, and a closed simulation rejects what awaits it', async () => {
        const { game, schema, info } = terrainGame('workers-reloaded');
        schema.workers.forEach((worker, i) => { worker.shape = `F00000000000000${i.toString(16).toUpperCase()}`; });
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        const embed = embedOf(schema);
        const sim = Simulation.create(game, embed.page(), schema, {});
        sim.frame();
        // Another program takes its place (a dev server's next build), whose workers are in another order, one of them
        // taking other values and one gone
        const kept = Terrain.buildHeights(3, 4), other = Terrain.describe('hills', 1, new Vec3(1, 2, 3)), gone = Terrain.nothing();
        const cancelled = Workers.start(Terrain.buildHeights, {}, 5, 6);
        cancelled.cancel();
        const moved = { ...schema, workers: schema.workers.filter(w => w.name !== 'Terrain_nothing').reverse()
            .map(w => (w.name === 'Terrain_describe' ? { ...w, shape: 'F0000000000000FF' } : w)) };
        const next = embedOf(moved);
        await sim.reload(game, next.page());
        assert.equal(next.workAgainCalls, 3, 'cancelled work is not started again');
        const [work, ...rest] = next.pendingWork;
        assert.equal(rest.length, 0);
        assert.equal(moved.workers[work.worker].name, 'Terrain_buildHeights');
        assert.deepEqual([...new Int32Array(work.inputs.buffer, 0, 2)], [3, 4]);
        floats(next, work.number, [1, 2]);
        sim.frame();
        assert.deepEqual(await kept, [1, 2]);
        const refused = await settled(other), missing = await settled(gone);
        assert.equal(refused.error.code, 'PWB0019');
        assert.match(refused.error.message, /Terrain\.describe has no result: the game was built again while it ran, and the new build's worker takes or returns other values\. Start it again\./);
        assert.equal(missing.error.code, 'PWB0019');
        assert.match(missing.error.message, /Terrain\.nothing has no result: the game was built again while it ran, and the new build has no such worker\./);
        assert.equal(next.works.size, 0);
        // ...and the next program's own work is its own
        const again = Terrain.buildHeights(5, 6);
        floats(next, next.pendingWork[0].number, [1]);
        sim.frame();
        assert.deepEqual(await again, [1]);

        const open = Terrain.buildHeights(7, 8);
        sim.close();
        const third = await settled(open);
        assert.equal(third.error.code, 'PWB0019');
        assert.match(third.error.message, /Terrain\.buildHeights has no result: the simulation was closed while it ran\./);
        const after = await settled(Terrain.buildHeights(1, 2));
        assert.equal(after.error.code, 'PWB0018', 'closed, no game is running');
    });

    await test('a static @view async is not called again for an entity while its last call there waits', async () => {
        const { game, schema, info } = terrainGame('workers-static-view');
        const calls = [], shown = [];
        let fail = false;
        class Terrain extends Simulated {
            static async each(terrain) {
                calls.push(terrain.seed);
                const heights = await Terrain.buildHeights(terrain.seed, 2);
                if (fail) throw new Error('the view failed');
                shown.push(`${terrain.seed}: ${heights.length}`);
            }
            static plain() {}
        }
        bindSimulated(Terrain, { ...info, staticViews: [
            { method: 'each', components: ['Terrain'], waits: true },
            { method: 'plain', components: ['Terrain'] },
        ] });
        schema.workers[0].shape = '00000000000000F0';
        const embed = embedOf(schema, 2);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            assert.deepEqual(calls, [7, 8], 'each entity has its own call');
            sim.frame();
            sim.frame();
            assert.deepEqual(calls, [7, 8], 'neither is called again while it waits');
            // The first entity's is done: it alone is called again, at the next frame
            const [first, second] = embed.pendingWork;
            floats(embed, first.number, [1, 2]);
            sim.frame();
            await turn();
            assert.deepEqual(shown, ['7: 2']);
            sim.frame();
            assert.deepEqual(calls, [7, 8, 7]);

            // A rejection is said once, as an error nothing caught, and the view is called again
            fail = true;
            floats(embed, second.number, [1]);
            sim.frame();
            await turn();
            assert.equal(reported.length, 1);
            assert.match(reported[0].message, /the view failed/);
            fail = false;
            reported.length = 0;
            sim.frame();
            assert.deepEqual(calls, [7, 8, 7, 8]);

            // A view goes on waiting as the next build takes over, which its worker was started again in...
            const next = embedOf(schema, 2);
            await sim.reload(game, next.page());
            sim.frame();
            assert.equal(next.workAgainCalls, 2);
            assert.deepEqual(calls, [7, 8, 7, 8]);
            // ...and one that takes other values isn't an error to fix: the view starts it again where it's called again
            const other = embedOf({ ...schema, workers: schema.workers.map(w => ({ ...w, shape: '00000000000000F1' })) }, 2);
            await sim.reload(game, other.page());
            sim.frame();
            await turn();
            assert.deepEqual(reported, []);
            sim.frame();
            assert.deepEqual(calls, [7, 8, 7, 8, 7, 8]);
        } finally {
            sim.close();
        }
        await turn();
        assert.deepEqual(reported, [], 'closing says nothing of the views that waited');
    });

    await test('an instance @view async under @purrnet/three is not called again for its object while it waits', async () => {
        const { game, schema, info } = terrainGame('workers-instance-view');
        const calls = [];
        let plain = 0;
        class Terrain extends Simulated {
            async show(model) {
                calls.push(this.seed);
                const heights = await Terrain.buildHeights(this.seed, 2);
                model.userData.heights = heights;
            }
            count() { plain++; }
        }
        const original = Terrain.prototype.count;
        bindSimulated(Terrain, { ...info, views: ['show', 'count'], waits: ['show'] });
        assert.equal(Terrain.prototype.count, original, 'a view that is not async is the method it was');
        const embed = embedOf(schema, 2);
        const sim = ThreeSimulation.create(game, embed.page(), schema, { scene: new Scene() });
        try {
            sim.models(Terrain, () => new Mesh());
            sim.frame();
            sim.frame();
            sim.frame();
            assert.deepEqual(calls, [7, 8]);
            assert.equal(plain, 6);
            floats(embed, embed.pendingWork[1].number, [3, 4, 5]);
            sim.frame();
            await turn();
            const [, second] = sim.entities(Terrain);
            assert.deepEqual(sim.modelOf(second).userData.heights, [3, 4, 5]);
            sim.frame();
            assert.deepEqual(calls, [7, 8, 8]);
        } finally {
            sim.close();
        }
        await turn();
        assert.deepEqual(reported, []);
    });

    await test("a worker's own priority and a call's reach the game, and a task's is changed while its work waits", async () => {
        const { game, schema, info } = terrainGame('workers-priority');
        class Terrain extends Simulated {}
        // As the build binds `@worker({ priority: "background" }) static async nothing()`
        bindSimulated(Terrain, { ...info, workers: info.workers.map(w => (w.method === 'nothing' ? { ...w, priority: 'background' } : w)) });
        const embed = embedOf(schema);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            // None of these six is finished: each ends with the simulation, which is no error of this test's
            for (const left of [
                Terrain.nothing(),
                Workers.start(Terrain.nothing, {}),
                Workers.start(Terrain.nothing, { priority: 'urgent' }),
                Workers.start(Terrain.nothing, { priority: 'normal' }),
                Terrain.buildHeights(1, 2),
                Workers.start(Terrain.buildHeights, {}, 1, 2),
            ]) left.catch(error => assert.equal(error.code, 'PWB0019'));
            const task = Workers.start(Terrain.buildHeights, { priority: 'background' }, 5, 6);
            assert.deepEqual(embed.pendingWork.map(w => [w.worker, w.priority]), [[3, 2], [3, 2], [3, 1], [3, 0], [0, 0], [0, 0], [0, 2]],
                "0 normal, 1 urgent, 2 background: the worker's own unless the call says one");
            const started = embed.pendingWork[6];
            assert.deepEqual([...new Int32Array(started.inputs.buffer, 0, 2)], [5, 6], 'the values after the options are the worker\'s');

            // A task isn't a Promise, and is awaited like one
            assert.ok(!(task instanceof Promise));
            assert.equal(typeof task.then, 'function');
            task.setPriority('urgent');
            assert.equal(embed.workPriorityCalls, 1);
            assert.equal(started.priority, 1);
            assert.throws(() => task.setPriority('high'), error => error.code === 'PWB0013'
                && /A task's priority must be "normal", "urgent" or "background", not "high"/.test(error.message));
            const after = [];
            task.finally(() => after.push('finally'));
            const length = task.then(heights => heights.length);
            floats(embed, started.number, [1, 2, 3]);
            sim.frame();
            assert.deepEqual(await task, [1, 2, 3]);
            assert.equal(await length, 3);
            assert.deepEqual(after, ['finally']);
            task.setPriority('background');
            assert.equal(embed.workPriorityCalls, 1, 'done: the game is told nothing');

            // What the plain call rejects with, the task does: values that are wrong, and no worker to run them
            const missing = await settled(Workers.start(Terrain.buildHeights, {}, 1));
            assert.equal(missing.error.code, 'PWB0013');
            assert.match(missing.error.message, /Terrain\.buildHeights needs size\. It takes seed, size\./);
            const caught = await Workers.start(Terrain.buildHeights, { priority: 'urgent' }, 'one', 2).catch(error => error.code);
            assert.equal(caught, 'PWB0013');

            // What isn't a worker, or isn't a priority, is said where it's written
            for (const [call, says] of [
                [() => Workers.start(() => Promise.resolve(1), {}), /Workers\.start's first value must be a class's @worker method, as in Workers\.start\(Terrain\.buildHeights, \{ priority: "urgent" \}, seed, 32\), not a function/],
                [() => Workers.start(Terrain, {}), /must be a class's @worker method/],
                [() => Workers.start(Terrain.buildHeights, 'urgent', 1, 2), /Workers\.start's second value must be its options, \{ priority: "urgent" \} or \{\}, not "urgent"/],
                [() => Workers.start(Terrain.buildHeights, { priority: 'high' }, 1, 2), /Workers\.start's priority must be "normal", "urgent" or "background", not "high"/],
                [() => Workers.start(Terrain.buildHeights, { priority: 1 }, 1, 2), /must be "normal", "urgent" or "background", not 1/],
            ]) {
                assert.throws(call, error => error instanceof PurrError && error.code === 'PWB0013' && says.test(error.message));
            }
            assert.equal(embed.workCalls, 7, 'none of those started anything');
        } finally {
            sim.close();
        }
        const none = await settled(Workers.start(Terrain.buildHeights, {}, 1, 2));
        assert.equal(none.error.code, 'PWB0018');
        assert.match(none.error.message, /Terrain\.buildHeights needs a compiled worker.*Rebuild/);
    });

    await test('a cancelled task never settles, and its work is ended in the game', async () => {
        const { game, schema, info } = terrainGame('workers-cancel');
        class Terrain extends Simulated {}
        bindSimulated(Terrain, info);
        const embed = embedOf(schema);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const heard = [];
            const hear = (task, name) => {
                task.then(() => heard.push(`${name} done`), () => heard.push(`${name} failed`));
                task.finally(() => heard.push(`${name} finally`)).catch(() => {});
                (async () => {
                    await task;
                    heard.push(`${name} awaited`);
                })().catch(() => heard.push(`${name} threw`));
            };
            const waiting = Workers.start(Terrain.buildHeights, {}, 1, 2);
            const kept = Workers.start(Terrain.buildHeights, {}, 3, 4);
            hear(waiting, 'waiting');
            hear(kept, 'kept');
            const [first, second] = embed.pendingWork;
            waiting.cancel();
            assert.equal(embed.workEndCalls, 1, 'ended at the line that cancels');
            assert.deepEqual([...embed.works.keys()], [second.number], 'the other work is left');
            waiting.cancel();
            waiting.setPriority('urgent');
            assert.equal(embed.workEndCalls, 1, 'cancelled twice: nothing');
            assert.equal(embed.workPriorityCalls, 0);

            // A result the game already had as it was cancelled is never read
            const late = Workers.start(Terrain.buildHeights, {}, 5, 6);
            hear(late, 'late');
            floats(embed, embed.pendingWork[1].number, [9]);
            late.cancel();
            floats(embed, second.number, [1, 2]);
            sim.frame();
            sim.frame();
            await turn();
            assert.deepEqual(heard.sort(), ['kept awaited', 'kept done', 'kept finally']);
            assert.equal(embed.workResultCalls, 1, "only the kept work's result was read");
            assert.equal(embed.works.size, 0);

            // Done: cancel does nothing
            const ended = embed.workEndCalls;
            kept.cancel();
            assert.equal(embed.workEndCalls, ended);
            assert.deepEqual(await kept, [1, 2]);

            // One that couldn't start is its rejection, and cancelling it is nothing
            const wrong = Workers.start(Terrain.buildHeights, {}, 1);
            wrong.cancel();
            assert.equal((await settled(wrong)).error.code, 'PWB0013');
            assert.equal(embed.workEndCalls, ended);

            // Closing rejects what's awaited, and not what was cancelled
            const open = Workers.start(Terrain.buildHeights, {}, 7, 8);
            const gone = Workers.start(Terrain.buildHeights, {}, 7, 8);
            hear(gone, 'gone');
            gone.cancel();
            heard.length = 0;
            sim.close();
            assert.equal((await settled(open)).error.code, 'PWB0019');
            await turn();
            assert.deepEqual(heard, []);
            open.cancel();
        } finally {
            sim.close();
        }
    });

    await test('a static @view async whose task was cancelled is called again, and no other is', async () => {
        const { game, schema, info } = terrainGame('workers-cancel-static-view');
        const calls = [], shown = [], tasks = new Map();
        class Terrain extends Simulated {
            static async each(terrain) {
                const seed = terrain.seed;
                calls.push(seed);
                // After an await of a worker's call, the task is still this call's
                const base = await Terrain.buildHeights(seed, 2);
                const task = Workers.start(Terrain.buildHeights, { priority: 'urgent' }, seed, 4);
                tasks.set(seed, task);
                const heights = await task;
                shown.push(`${seed}: ${base.length} ${heights.length}`);
            }
        }
        bindSimulated(Terrain, { ...info, staticViews: [{ method: 'each', components: ['Terrain'], waits: true }] });
        const embed = embedOf(schema, 2);
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            for (const pending of embed.pendingWork) floats(embed, pending.number, [1]);
            sim.frame();
            await turn();
            assert.deepEqual([...tasks.keys()], [7, 8]);
            assert.deepEqual(embed.pendingWork.map(w => w.priority), [1, 1]);
            sim.frame();
            assert.deepEqual(calls, [7, 8], 'both wait for their tasks');

            // A task of the page's own, awaited by no view, cancelled: no view is called again
            const own = Workers.start(Terrain.buildHeights, {}, 1, 2);
            own.then(() => {});
            own.cancel();
            sim.frame();
            assert.deepEqual(calls, [7, 8]);

            // The first entity's is cancelled: its view never goes on, and is called again at the next frame
            const [, second] = embed.pendingWork;
            tasks.get(7).cancel();
            sim.frame();
            await turn();
            assert.deepEqual(calls, [7, 8, 7]);
            assert.deepEqual(shown, []);
            sim.frame();
            assert.deepEqual(calls, [7, 8, 7], 'and waits again');
            // ...while the second's goes on with its result
            floats(embed, second.number, [1, 2, 3]);
            sim.frame();
            await turn();
            assert.deepEqual(shown, ['8: 1 3']);
            sim.frame();
            assert.deepEqual(calls, [7, 8, 7, 8]);
        } finally {
            sim.close();
        }
        await turn();
        assert.deepEqual(reported, []);
    });

    await test("an instance @view async whose task was cancelled is called again, and a task an older call read isn't the next call's", async () => {
        const { game, schema, info } = terrainGame('workers-cancel-instance-view');
        const calls = [];
        let task = null, old = null;
        class Terrain extends Simulated {
            async show(model) {
                calls.push('show');
                task = Workers.start(Terrain.buildHeights, {}, this.seed, 2);
                model.userData.heights = await task;
            }
            async other() {
                calls.push('other');
                if (!old) {
                    // Heard with then and not awaited: this call is over at once
                    old = Workers.start(Terrain.buildHeights, {}, 1, 2);
                    old.then(() => {});
                    return;
                }
                await Terrain.buildHeights(3, 4);
            }
        }
        bindSimulated(Terrain, { ...info, views: ['show', 'other'], waits: ['show', 'other'] });
        const embed = embedOf(schema);
        const sim = ThreeSimulation.create(game, embed.page(), schema, { scene: new Scene() });
        try {
            sim.models(Terrain, () => new Mesh());
            sim.frame();
            await turn();
            sim.frame();
            sim.frame();
            assert.deepEqual(calls, ['show', 'other', 'other'], 'show waits for its task, and other for its second call\'s worker');
            // The task other's first call heard is cancelled: its second call, which waits for something else, goes on waiting
            old.cancel();
            sim.frame();
            assert.deepEqual(calls, ['show', 'other', 'other']);
            // show's own task is cancelled: it is called again, and starts another
            const cancelled = task;
            cancelled.cancel();
            sim.frame();
            assert.deepEqual(calls, ['show', 'other', 'other', 'show']);
            assert.notEqual(task, cancelled);
            const [entity] = sim.entities(Terrain);
            floats(embed, embed.pendingWork.at(-1).number, [4, 5]);
            sim.frame();
            await turn();
            assert.deepEqual(sim.modelOf(entity).userData.heights, [4, 5]);
        } finally {
            sim.close();
        }
        await turn();
        assert.deepEqual(reported, []);
    });

    await test('speed: a list of 65,536 numbers out and back', async () => {
        const { game, schema, info } = terrainGame('workers-speed');
        class Terrain extends Simulated {}
        // A worker that takes a list, measured as a result's list is: the same reader and writer
        const types = [...schema.types, work('Terrain_smooth.inputs', [field('heights', 'List<float>', 'list', 0, 8, { element: 4, is: list(float) })], 8)];
        const speed = { ...schema, types, workers: [...schema.workers, { name: 'Terrain_smooth', inputs: types.length - 1, result: 3 }] };
        bindSimulated(Terrain, { ...info, workers: [...info.workers, { method: 'smooth', worker: 'Terrain_smooth', values: { heights: 'heights' } }] });
        const embed = embedOf(speed);
        const sim = Simulation.create(game, embed.page(), speed, {});
        try {
            sim.frame();
            const values = Array.from({ length: 65536 }, (_, i) => i / 4);
            const rounds = 20;
            let wrote = 0, read = 0;
            for (let round = 0; round < rounds; round++) {
                let at = performance.now();
                const promise = Terrain.smooth(values);
                wrote += performance.now() - at;
                const [started] = embed.pendingWork;
                assert.equal(started.inputs.length, 8 + 4 + 8 + 65536 * 4);
                floats(embed, started.number, values);
                at = performance.now();
                sim.frame();
                read += performance.now() - at;
                const back = await promise;
                assert.equal(back.length, 65536);
                assert.equal(back[65535], 65535 / 4);
            }
            console.log(`   65,536 floats: ${(wrote / rounds).toFixed(2)} ms to start a worker with them, ` +
                `${(read / rounds).toFixed(2)} ms for the frame that takes them back (mean of ${rounds})`);
        } finally {
            sim.close();
        }
    });
} finally {
    restoreWindow();
}
if (!process.exitCode) console.log(`workers: ${passed} passed`);
