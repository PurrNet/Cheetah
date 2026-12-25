// Repeatable benchmark & correctness check for reading structs and other match values on the page through
// `Simulation` (`web/packages/cheetah/src/simulation.ts`, `values.ts`, `authoring.ts`).
//
// Measures first read in a frame (packet decode + conversion) and repeated reads in the same frame for:
//   - plain struct (numbers + Vec3), struct holding an entity, nested struct, list of structs (8 items),
//   - non-struct values (i32, string, Vec3, Entity, i32[], Map<i32, Struct>),
//   - View/event delivery carrying a struct and a list of structs,
//   - worker results returning structs (must remain unfrozen),
//   - `sim.get`: a component of eight fields whole, and one of its fields by its name, with the bytes each leaves,
//   - a command's values written by the page, beside calls into the program that do nothing, as many as it would take to
//     hand the same values to the writer the engines share (purr/embed_view.h, purr_view_writer),
//   - handwritten direct baselines (decode with/without Object.freeze, and direct cached property read).
//
//   node web/tests/struct_read_bench.mjs [--entities 1000] [--rounds 200] [--warmup 30]
import assert from 'node:assert/strict';
import os from 'node:os';
import { ensureMockWindow, MockEmbed, TRANSFORM_TYPE, int, list, map, struct } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();

const { Simulation, Simulated } = await import(
    new URL('../packages/cheetah/dist/index.js', import.meta.url).href
);
const { bindSimulated } = await import(
    new URL('../packages/cheetah/dist/binding.js', import.meta.url).href
);

const args = process.argv.slice(2);
const numOpt = (name, fallback) => {
    const i = args.indexOf(name);
    if (i < 0 || i + 1 >= args.length) return fallback;
    const v = Number(args[i + 1]);
    return Number.isFinite(v) && v > 0 ? Math.floor(v) : fallback;
};

const ENTITIES = numOpt('--entities', 1000);
const ROUNDS = numOpt('--rounds', 200);
const WARMUP = numOpt('--warmup', 30);
const REPEAT_PASSES = 10; // passes per timed round for fast repeated reads

const field = (name, type, kind, offset, size, more = {}) => ({
    name, type, kind, dim: 1, ref: -1, offset, size, element: 0, ...more,
});

const game = {
    name: 'struct-read-bench',
    typesHash: 'hash-struct-read-bench',
    runtime: 'purr.js',
    program: { url: 'bench.wasm', sha256: '00' },
};
const comp = name => ({ kind: 'component', name, game });
const single = name => ({ kind: 'singleton', name, game });

// Schema indices:
// 0: Transform
// 1: Cell (struct: { x: int, y: int, offset: float3 }) -> 20 bytes
// 2: Aimed (struct: { at: int, target: Entity<AimedHero> }) -> 20 bytes
// 3: Frame (struct: { origin: Cell, aimed: Aimed }) -> 40 bytes
// 4: PlainStructComp (component: { cell: Cell }) -> 20 bytes
// 5: EntityStructComp (component: { aim: Aimed }) -> 20 bytes
// 6: NestedStructComp (component: { frame: Frame }) -> 40 bytes
// 7: ListStructComp (component: { aims: List<Aimed> }) -> 8 bytes
// 8: NumberComp (component: { hp: int }) -> 4 bytes
// 9: TextComp (component: { label: string }) -> 8 bytes
// 10: VecComp (component: { vel: float3 }) -> 12 bytes
// 11: EntityComp (component: { ally: Entity<EntityStructHero> }) -> 16 bytes
// 12: IntListComp (component: { scores: List<int> }) -> 8 bytes
// 13: MapStructComp (component: { byId: Map<int, Aimed> }) -> 32 bytes
// 14: PurrShown_StructBench (event: { self: Entity, a0: Aimed, a1: List<Aimed> }) -> 44 bytes
// 15: WorkerResult (work: { value: Frame }) -> 40 bytes

const schema = {
    typesHash: game.typesHash,
    enums: [],
    types: [
        TRANSFORM_TYPE, // 0
        {
            name: 'Cell', kind: 'struct', size: 20, fields: [
                field('x', 'int', 'int', 0, 4),
                field('y', 'int', 'int', 4, 4),
                field('offset', 'float3', 'float', 8, 12, { dim: 3 }),
            ],
        }, // 1
        {
            name: 'Aimed', kind: 'struct', size: 20, fields: [
                field('at', 'int', 'int', 0, 4),
                field('target', 'Entity<EntityStructHero>', 'entity', 4, 16),
            ],
        }, // 2
        {
            name: 'Frame', kind: 'struct', size: 40, fields: [
                field('origin', 'Cell', 'struct', 0, 20, { ref: 1 }),
                field('aimed', 'Aimed', 'struct', 20, 20, { ref: 2 }),
            ],
        }, // 3
        { name: 'PlainStructHero', kind: 'component', size: 20, fields: [field('cell', 'Cell', 'struct', 0, 20, { ref: 1 })] }, // 4
        { name: 'EntityStructHero', kind: 'component', size: 20, fields: [field('aim', 'Aimed', 'struct', 0, 20, { ref: 2 })] }, // 5
        { name: 'NestedStructHero', kind: 'component', size: 40, fields: [field('frame', 'Frame', 'struct', 0, 40, { ref: 3 })] }, // 6
        { name: 'ListStructHero', kind: 'component', size: 8, fields: [field('aims', 'List<Aimed>', 'list', 0, 8, { ref: 2, element: 20 })] }, // 7
        { name: 'NumberHero', kind: 'component', size: 4, fields: [field('hp', 'int', 'int', 0, 4)] }, // 8
        { name: 'TextHero', kind: 'component', size: 8, fields: [field('label', 'string', 'text', 0, 8)] }, // 9
        { name: 'VecHero', kind: 'component', size: 12, fields: [field('vel', 'float3', 'float', 0, 12, { dim: 3 })] }, // 10
        { name: 'EntityHero', kind: 'component', size: 16, fields: [field('ally', 'Entity<EntityStructHero>', 'entity', 0, 16)] }, // 11
        { name: 'IntListHero', kind: 'component', size: 8, fields: [field('scores', 'List<int>', 'list', 0, 8, { element: 4, is: list(int) })] }, // 12
        { name: 'MapStructHero', kind: 'component', size: 32, fields: [field('byId', 'Map<int, Aimed>', 'map', 0, 32, { is: map(int, struct('Aimed')) })] }, // 13
        {
            name: 'PurrShown_StructBench', kind: 'event', size: 44, fields: [
                field('self', 'Entity', 'entity', 0, 16),
                field('a0', 'Aimed', 'struct', 16, 20, { ref: 2 }),
                field('a1', 'List<Aimed>', 'list', 36, 8, { ref: 2, element: 20 }),
            ],
        }, // 14
        { name: 'Bench_build.result', kind: 'work', size: 40, fields: [field('value', 'Frame', 'struct', 0, 40, { ref: 3 })] }, // 15
        { name: 'PlainStructHeroStatics', kind: 'singleton', size: 20, fields: [field('home', 'Cell', 'struct', 0, 20, { ref: 1 })] }, // 16
        {
            name: 'Region', kind: 'struct', size: 12, fields: [
                field('id', 'int', 'int', 0, 4),
                field('parts', 'List<Region>', 'list', 4, 8, { ref: 17, element: 12 }),
            ],
        }, // 17 (self-referential struct via list)
        { name: 'RegionStatics', kind: 'singleton', size: 12, fields: [field('root', 'Region', 'struct', 0, 12, { ref: 17 })] }, // 18
    ],
    workers: [{ name: 'Bench_build', inputs: -1, result: 15 }],
};

let shownCount = 0;
let lastShown = null;
class PlainStructHero extends Simulated {}
class EntityStructHero extends Simulated {
    shown0(captured) {
        shownCount++;
        lastShown = captured;
    }
}
class NestedStructHero extends Simulated {}
class ListStructHero extends Simulated {}
class NumberHero extends Simulated {}
class TextHero extends Simulated {}
class VecHero extends Simulated {}
class EntityHero extends Simulated {}
class IntListHero extends Simulated {}
class MapStructHero extends Simulated {}

const bind = (cls, name, fields, extra = {}) => bindSimulated(cls, {
    name, game, component: comp(name), statics: null, fields, staticFields: {},
    commands: {}, views: [], heard: [], shown: [], ...extra,
});

bind(PlainStructHero, 'PlainStructHero', { cell: 'cell' }, {
    statics: single('PlainStructHeroStatics'),
    staticFields: { home: 'home' },
});
bind(EntityStructHero, 'EntityStructHero', { aim: 'aim' }, {
    shown: [{ event: 'PurrShown_StructBench', method: 'shown0', isStatic: false, verified: false }],
    workers: [{ method: 'build', worker: 'Bench_build', values: {} }],
});
class RegionHolder extends Simulated {}
bind(RegionHolder, 'RegionHolder', {}, {
    statics: single('RegionStatics'),
    staticFields: { root: 'root' },
});
bind(NestedStructHero, 'NestedStructHero', { frame: 'frame' });
bind(ListStructHero, 'ListStructHero', { aims: 'aims' });
bind(NumberHero, 'NumberHero', { hp: 'hp' });
bind(TextHero, 'TextHero', { label: 'label' });
bind(VecHero, 'VecHero', { vel: 'vel' });
bind(EntityHero, 'EntityHero', { ally: 'ally' });
bind(IntListHero, 'IntListHero', { scores: 'scores' });
bind(MapStructHero, 'MapStructHero', { byId: 'byId' });

const CLASS_COUNT = 10;
const TOTAL_ENTITIES = ENTITIES * CLASS_COUNT;
const rowsFor = (group) => Array.from({ length: ENTITIES }, (_, i) => group * ENTITIES + i);
const GROUP_ROWS = Array.from({ length: CLASS_COUNT }, (_, g) => rowsFor(g));
// Group 1 is EntityStructHero (rows [ENTITIES .. 2*ENTITIES - 1]), which Aimed.target points to.
const TARGET_BASE = 1 * ENTITIES;

// Pre-build reusable payloads for lists, maps and text so MockEmbed serialization stays fast.
const writeTarget = (view, at, row) => {
    view.setUint32(at, 1, true);
    view.setUint32(at + 4, 0, true);
    view.setUint32(at + 8, row + 1, true);
    view.setUint32(at + 12, 0, true);
};

const LIST_LEN = 8;
const aimsPayload = new Uint8Array(LIST_LEN * 20);
{
    const dv = new DataView(aimsPayload.buffer);
    for (let i = 0; i < LIST_LEN; i++) {
        dv.setInt32(i * 20, 100 + i, true);
        writeTarget(dv, i * 20 + 4, TARGET_BASE + (i % ENTITIES));
    }
}

const scoresPayload = new Uint8Array(new Int32Array([10, 20, 30, 40, 50, 60, 70, 80]).buffer);

const MAP_LEN = 4;
const mapKeysBytes = (MAP_LEN * 4 + 7) & ~7;
const mapPayload = new Uint8Array(8 + mapKeysBytes + MAP_LEN * 20);
{
    const dv = new DataView(mapPayload.buffer);
    dv.setUint32(0, MAP_LEN, true);
    for (let i = 0; i < MAP_LEN; i++) {
        dv.setInt32(8 + i * 4, i + 1, true);
        const valAt = 8 + mapKeysBytes + i * 20;
        dv.setInt32(valAt, 200 + i, true);
        writeTarget(dv, valAt + 4, TARGET_BASE + (i % ENTITIES));
    }
}

let emitEvents = 0;
let staticTick = 0;

const embed = new MockEmbed({
    schema,
    memoryPages: 512, // 32 MiB
    writeScene: (w) => {
        if (!w.again) staticTick++;
        w.writeEntities(TOTAL_ENTITIES);
        const labelHandle = w.internString('hero-unit');
        const aimsHandle = w.internBytes(aimsPayload);
        const scoresHandle = w.internBytes(scoresPayload);
        const mapHandle = w.internBytes(mapPayload);
        const childRegion = new Uint8Array(12);
        new DataView(childRegion.buffer).setInt32(0, 2, true);
        const childRegionHandle = w.internBytes(childRegion);

        w.writeDenseComponent(0, 40, TOTAL_ENTITIES, () => {});
        w.writeComponent(4, 20, GROUP_ROWS[0], (v, at, _row, i) => {
            v.setInt32(at, i, true);
            v.setInt32(at + 4, i + 1, true);
            v.setFloat32(at + 8, i * 0.5, true);
            v.setFloat32(at + 12, 1.0, true);
            v.setFloat32(at + 16, -2.0, true);
        });
        w.writeComponent(5, 20, GROUP_ROWS[1], (v, at, _row, i) => {
            v.setInt32(at, i * 3, true);
            writeTarget(v, at + 4, TARGET_BASE + ((i + 1) % ENTITIES));
        });
        w.writeComponent(6, 40, GROUP_ROWS[2], (v, at, _row, i) => {
            v.setInt32(at, i, true);
            v.setInt32(at + 4, i + 2, true);
            v.setFloat32(at + 8, 1.5, true);
            v.setFloat32(at + 12, 2.5, true);
            v.setFloat32(at + 16, 3.5, true);
            v.setInt32(at + 20, i * 5, true);
            writeTarget(v, at + 24, TARGET_BASE + ((i + 1) % ENTITIES));
        });
        w.writeComponent(7, 8, GROUP_ROWS[3], (v, at) => {
            v.setUint32(at, aimsHandle, true);
        });
        w.writeComponent(8, 4, GROUP_ROWS[4], (v, at, _row, i) => {
            v.setInt32(at, 100 + i, true);
        });
        w.writeComponent(9, 8, GROUP_ROWS[5], (v, at) => {
            v.setUint32(at, labelHandle, true);
        });
        w.writeComponent(10, 12, GROUP_ROWS[6], (v, at, _row, i) => {
            v.setFloat32(at, i, true);
            v.setFloat32(at + 4, 2, true);
            v.setFloat32(at + 8, 3, true);
        });
        w.writeComponent(11, 16, GROUP_ROWS[7], (v, at, _row, i) => {
            writeTarget(v, at, TARGET_BASE + ((i + 1) % ENTITIES));
        });
        w.writeComponent(12, 8, GROUP_ROWS[8], (v, at) => {
            v.setUint32(at, scoresHandle, true);
        });
        w.writeComponent(13, 32, GROUP_ROWS[9], (v, at) => {
            v.setUint32(at, mapHandle, true);
        });
        w.writeSingleton(16, 20, (v, at) => {
            v.setInt32(at, staticTick, true);
            v.setInt32(at + 4, staticTick * 2, true);
            v.setFloat32(at + 8, 1, true);
            v.setFloat32(at + 12, 2, true);
            v.setFloat32(at + 16, 3, true);
        });
        w.writeSingleton(18, 12, (v, at) => {
            v.setInt32(at, 1, true);
            v.setUint32(at + 4, childRegionHandle, true);
        });
        if (emitEvents > 0) {
            const events = new Array(emitEvents);
            for (let i = 0; i < emitEvents; i++) {
                events[i] = {
                    type: 14, predicted: true, verified: false, target: [0, 0, 0, 0], size: 44,
                    write: (v, at) => {
                        writeTarget(v, at, TARGET_BASE + (i % ENTITIES));
                        v.setInt32(at + 16, 42 + i, true);
                        writeTarget(v, at + 20, TARGET_BASE + ((i + 1) % ENTITIES));
                        v.setUint32(at + 36, aimsHandle, true);
                    },
                };
            }
            w.writeEvents(events);
        }
    },
});

function summarize(samplesNsPerOp) {
    const sorted = samplesNsPerOp.slice().sort((a, b) => a - b);
    const mean = sorted.reduce((a, b) => a + b, 0) / sorted.length;
    const at = p => sorted[Math.min(sorted.length - 1, Math.ceil(sorted.length * p) - 1)];
    return { median: at(0.5), mean, p95: at(0.95), min: sorted[0] };
}

function measurePerOp(opsPerRound, setupRound, runRound) {
    for (let i = 0; i < WARMUP; i++) {
        if (setupRound) setupRound();
        runRound();
    }
    const samples = new Array(ROUNDS);
    for (let i = 0; i < ROUNDS; i++) {
        if (setupRound) setupRound();
        const t0 = process.hrtime.bigint();
        runRound();
        const dt = Number(process.hrtime.bigint() - t0);
        samples[i] = dt / opsPerRound;
    }
    return summarize(samples);
}

const sim = Simulation.create(game, embed.page(), schema, {});
try {
    sim.frame();

    const plainList = sim.entities(PlainStructHero);
    const entityStructList = sim.entities(EntityStructHero);
    const nestedList = sim.entities(NestedStructHero);
    const structListList = sim.entities(ListStructHero);
    const numberList = sim.entities(NumberHero);
    const textList = sim.entities(TextHero);
    const vecList = sim.entities(VecHero);
    const entityList = sim.entities(EntityHero);
    const intListList = sim.entities(IntListHero);
    const mapList = sim.entities(MapStructHero);

    // --- Correctness assertions ---
    {
        const c0 = plainList[0].cell;
        assert.equal(c0.x, 0);
        assert.equal(c0.y, 1);
        assert.equal(c0.offset.y, 1);
        assert.ok(Object.isFrozen(c0), 'plain struct must be frozen');
        assert.deepEqual(Object.keys(c0), ['x', 'y', 'offset']);
        assert.throws(() => { c0.x = 99; }, TypeError);
        assert.equal(plainList[0].cell, c0, 'repeated read returns same frozen struct');

        // Static struct field: frozen, cached within frame, refreshes next frame
        const h0 = PlainStructHero.home;
        assert.equal(h0.x, staticTick);
        assert.equal(h0.y, staticTick * 2);
        assert.ok(Object.isFrozen(h0), 'static struct must be frozen');
        assert.equal(PlainStructHero.home, h0, 'repeated static struct read returns same object in frame');

        // Self-referential struct via list (Region -> List<Region>)
        const rootRegion = RegionHolder.root;
        assert.equal(rootRegion.id, 1);
        assert.equal(rootRegion.parts.length, 1);
        assert.equal(rootRegion.parts[0].id, 2);
        assert.equal(rootRegion.parts[0].parts.length, 0);
        assert.ok(Object.isFrozen(rootRegion) && Object.isFrozen(rootRegion.parts) && Object.isFrozen(rootRegion.parts[0]));

        const a0 = entityStructList[0].aim;
        assert.equal(a0.at, 0);
        assert.equal(a0.target, entityStructList[1], 'entity inside struct resolves to its Simulated class object');
        assert.ok(Object.isFrozen(a0), 'entity struct must be frozen');
        assert.throws(() => { a0.at = 99; }, TypeError);

        const n0 = nestedList[0].frame;
        assert.equal(n0.origin.y, 2);
        assert.equal(n0.aimed.target, entityStructList[1]);
        assert.ok(Object.isFrozen(n0) && Object.isFrozen(n0.origin) && Object.isFrozen(n0.aimed), 'nested structs must be frozen');

        const l0 = structListList[0].aims;
        assert.equal(l0.length, LIST_LEN);
        assert.equal(l0[0].at, 100);
        assert.equal(l0[0].target, entityStructList[0]);
        assert.ok(Object.isFrozen(l0) && Object.isFrozen(l0[0]), 'list of structs and its elements must be frozen');
        assert.throws(() => { l0.push(a0); }, TypeError);
        assert.throws(() => { l0[0].at = 1; }, TypeError);

        const s0 = intListList[0].scores;
        assert.deepEqual([...s0], [10, 20, 30, 40, 50, 60, 70, 80]);
        assert.ok(Object.isFrozen(s0), 'list of ints must be frozen');

        const m0 = mapList[0].byId;
        assert.ok(m0 instanceof Map);
        assert.equal(m0.size, MAP_LEN);
        assert.equal(m0.get(1).at, 200);
        assert.equal(m0.get(1).target, entityStructList[0]);
        assert.ok(Object.isFrozen(m0.get(1)), 'struct inside Map must be frozen');
        // Mutating the Map returned to the page must not corrupt subsequent reads in the same frame
        m0.set(999, a0);
        assert.equal(mapList[0].byId.has(999), false, 'mutating returned Map must not affect later reads');

        // Event / View delivery
        emitEvents = 1;
        shownCount = 0;
        sim.frame();
        assert.equal(PlainStructHero.home.x, staticTick, 'static struct refreshes on next frame');
        assert.equal(shownCount, 1);
        assert.ok(Object.isFrozen(lastShown.a0) && Object.isFrozen(lastShown.a1) && Object.isFrozen(lastShown.a1[0]));
        assert.equal(lastShown.a0.target, entityStructList[1]);
        assert.equal(lastShown.a1[0].target, entityStructList[0]);
        emitEvents = 0;

        // Worker result must NOT be frozen
        const workPromise = EntityStructHero.build();
        const [started] = embed.pendingWork;
        embed.finishWork(started.number, w => {
            w.writeSingleton(15, 40, (v, at) => {
                v.setInt32(at, 7, true);
                v.setInt32(at + 4, 8, true);
                v.setFloat32(at + 8, 1, true);
                v.setFloat32(at + 12, 2, true);
                v.setFloat32(at + 16, 3, true);
                v.setInt32(at + 20, 9, true);
            });
        });
        sim.frame();
        const built = await workPromise;
        assert.equal(built.origin.x, 7);
        assert.equal(built.aimed.at, 9);
        assert.ok(!Object.isFrozen(built) && !Object.isFrozen(built.origin) && !Object.isFrozen(built.aimed),
            'worker result structs must stay unfrozen');
        built.origin.x = 77;
        assert.equal(built.origin.x, 77);
    }

    // --- Benchmarks ---
    let sink = 0;
    const results = {};

    // Helper: advance frame so component caches clear (without re-writing events)
    const nextFrame = () => sim.frame();

    // 1. First read in a frame (real Simulation: decode + conversion + freeze)
    results['first.plainStruct'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += plainList[i].cell.x;
        sink ^= s;
    });
    results['first.entityStruct'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += entityStructList[i].aim.at;
        sink ^= s;
    });
    results['first.nestedStruct'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += nestedList[i].frame.aimed.at;
        sink ^= s;
    });
    results['first.structList8'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += structListList[i].aims.length;
        sink ^= s;
    });
    results['first.number'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += numberList[i].hp;
        sink ^= s;
    });
    results['first.string'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += textList[i].label.length;
        sink ^= s;
    });
    results['first.vec3'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += vecList[i].vel.x;
        sink ^= s;
    });
    results['first.entity'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += entityList[i].ally ? 1 : 0;
        sink ^= s;
    });
    results['first.intList8'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += intListList[i].scores.length;
        sink ^= s;
    });
    results['first.mapStruct4'] = measurePerOp(ENTITIES, nextFrame, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) s += mapList[i].byId.size;
        sink ^= s;
    });

    // 2. Repeated reads in the same frame (cached component -> getter -> pageValue)
    sim.frame();
    for (let i = 0; i < ENTITIES; i++) {
        sink ^= plainList[i].cell.x;
        sink ^= entityStructList[i].aim.at;
        sink ^= nestedList[i].frame.aimed.at;
        sink ^= structListList[i].aims.length;
        sink ^= numberList[i].hp;
        sink ^= textList[i].label.length;
        sink ^= vecList[i].vel.x;
        sink ^= entityList[i].ally ? 1 : 0;
        sink ^= intListList[i].scores.length;
        sink ^= mapList[i].byId.size;
    }

    results['repeat.plainStruct'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += plainList[i].cell.x;
        }
        sink ^= s;
    });
    results['repeat.entityStruct'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += entityStructList[i].aim.at;
        }
        sink ^= s;
    });
    results['repeat.nestedStruct'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += nestedList[i].frame.aimed.at;
        }
        sink ^= s;
    });
    results['repeat.structList8'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += structListList[i].aims.length;
        }
        sink ^= s;
    });
    results['repeat.number'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += numberList[i].hp;
        }
        sink ^= s;
    });
    results['repeat.string'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += textList[i].label.length;
        }
        sink ^= s;
    });
    results['repeat.vec3'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += vecList[i].vel.x;
        }
        sink ^= s;
    });
    results['repeat.entity'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += entityList[i].ally ? 1 : 0;
        }
        sink ^= s;
    });
    results['repeat.intList8'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += intListList[i].scores.length;
        }
        sink ^= s;
    });
    results['repeat.mapStruct4'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += mapList[i].byId.size;
        }
        sink ^= s;
    });

    // 3. View event delivery carrying (Aimed, Aimed[]) on a dedicated small Simulation (isolates event cost from 10k entities)
    const EVENT_BATCH = 200;
    const evGame = { name: 'ev-bench', typesHash: 'hash-ev-bench', runtime: 'purr.js', program: { url: 'ev.wasm', sha256: '00' } };
    const evSchema = {
        typesHash: evGame.typesHash,
        enums: [],
        types: [
            TRANSFORM_TYPE, // 0
            {
                name: 'Aimed', kind: 'struct', size: 20, fields: [
                    field('at', 'int', 'int', 0, 4),
                    field('target', 'Entity<EvHero>', 'entity', 4, 16),
                ],
            }, // 1
            { name: 'EvHero', kind: 'component', size: 4, fields: [field('id', 'int', 'int', 0, 4)] }, // 2
            {
                name: 'PurrShown_EvBench', kind: 'event', size: 44, fields: [
                    field('self', 'Entity', 'entity', 0, 16),
                    field('a0', 'Aimed', 'struct', 16, 20, { ref: 1 }),
                    field('a1', 'List<Aimed>', 'list', 36, 8, { ref: 1, element: 20 }),
                ],
            }, // 3
        ],
    };
    class EvHero extends Simulated {
        shown0(captured) {
            shownCount++;
            lastShown = captured;
        }
    }
    bindSimulated(EvHero, {
        name: 'EvHero', game: evGame, component: { kind: 'component', name: 'EvHero', game: evGame },
        statics: null, fields: { id: 'id' }, staticFields: {}, commands: {}, views: [], heard: [],
        shown: [{ event: 'PurrShown_EvBench', method: 'shown0', isStatic: false, verified: false }],
    });
    const evAims = new Uint8Array(LIST_LEN * 20);
    {
        const dv = new DataView(evAims.buffer);
        for (let i = 0; i < LIST_LEN; i++) {
            dv.setInt32(i * 20, 100 + i, true);
            writeTarget(dv, i * 20 + 4, i % 8);
        }
    }
    const evList = Array.from({ length: EVENT_BATCH }, (_, i) => ({
        type: 3, predicted: true, verified: false, target: [0, 0, 0, 0], size: 44,
        write: (v, at) => {
            writeTarget(v, at, i % 8);
            v.setInt32(at + 16, 42 + i, true);
            writeTarget(v, at + 20, (i + 1) % 8);
        },
    }));
    const evEmbed = new MockEmbed({
        schema: evSchema,
        memoryPages: 64,
        writeScene: (w) => {
            w.writeEntities(8);
            const h = w.internBytes(evAims);
            w.writeDenseComponent(0, 40, 8, () => {});
            w.writeDenseComponent(2, 4, 8, (v, vals, c, s) => { for (let i = 0; i < c; i++) v.setInt32(vals + i * s, i, true); });
            w.writeEvents(evList.map(ev => ({
                ...ev,
                write: (v, at) => { ev.write(v, at); v.setUint32(at + 36, h, true); },
            })));
        },
    });
    const evSim = Simulation.create(evGame, evEmbed.page(), evSchema, {});
    try {
        shownCount = 0;
        evSim.frame();
        assert.equal(shownCount, EVENT_BATCH);
        assert.ok(Object.isFrozen(lastShown.a0) && Object.isFrozen(lastShown.a1) && Object.isFrozen(lastShown.a1[0]));
        results['event.viewStructAndList'] = measurePerOp(EVENT_BATCH, null, () => {
            shownCount = 0;
            evSim.frame();
            sink ^= shownCount;
        });
    } finally {
        evSim.close();
    }

    // 4. sim.get, by a component and by a class: every field to read one, and that one by its name
    const getGame = { name: 'get-bench', typesHash: 'hash-get-bench', runtime: 'purr.js', program: { url: 'get.wasm', sha256: '00' } };
    const vector = { dim: 3 };
    const getSchema = { typesHash: getGame.typesHash, enums: [], types: [TRANSFORM_TYPE, { name: 'Racer', kind: 'component', size: 48, fields: [
        field('speed', 'float', 'float', 0, 4), field('laps', 'int', 'int', 4, 4), field('at', 'float3', 'float', 8, 12, vector),
        field('aim', 'float3', 'float', 20, 12, vector), field('ready', 'bool', 'bool', 32, 1), field('team', 'int', 'int', 36, 4),
        field('fuel', 'float', 'float', 40, 4), field('place', 'int', 'int', 44, 4)] }] };
    const Racer = { kind: 'component', name: 'Racer', game: getGame };
    class RacerClass extends Simulated {}
    bindSimulated(RacerClass, { name: 'Racer', game: getGame, component: Racer, statics: null, staticFields: {}, commands: {}, views: [],
        heard: [], shown: [], fields: Object.fromEntries(getSchema.types[1].fields.map(({ name }) => [name, name])) });
    const getEmbed = new MockEmbed({ schema: getSchema, memoryPages: 64, writeScene: w => {
        w.writeEntities(ENTITIES);
        w.writeDenseComponent(1, 48, ENTITIES, (v, vals, c, s) => { for (let i = 0; i < c; i++) v.setFloat32(vals + i * s, i, true); });
    } });
    const getSim = Simulation.create(getGame, getEmbed.page(), getSchema, {});
    try {
        getSim.frame();
        const racers = getSim.entities(Racer);
        const reads = {
            'get.whole': racer => getSim.get(racer, Racer).speed,
            'get.number': racer => getSim.get(racer, Racer, 'speed'),
            'get.vec3': racer => getSim.get(racer, Racer, 'aim').x,
            'get.classWhole': racer => getSim.get(racer, RacerClass).speed,
            'get.classNumber': racer => getSim.get(racer, RacerClass, 'speed'),
        };
        for (const [name, read] of Object.entries(reads)) {
            assert.equal(read(racers[1]), name === 'get.vec3' ? 0 : 1, name);
            const round = () => {
                let s = 0;
                for (let i = 0; i < ENTITIES; i++) s += read(racers[i]);
                sink ^= s;
            };
            results[name] = measurePerOp(ENTITIES, null, round);
            // What a round leaves on the heap: the middle of those no collection fell in
            const left = [];
            for (let i = 0; i < 41; i++) {
                const before = process.memoryUsage().heapUsed;
                round();
                const grew = process.memoryUsage().heapUsed - before;
                if (grew >= 0) left.push(grew / ENTITIES);
            }
            results[name].bytes = left.sort((a, b) => a - b)[left.length >> 1];
        }
    } finally {
        getSim.close();
    }

    // 5. A command's values: a struct of two numbers and a vector, a list of eight structs, and three numbers with a text
    const nothing = new WebAssembly.Instance(new WebAssembly.Module(Uint8Array.of(0, 97, 115, 109, 1, 0, 0, 0,
        1, 7, 1, 96, 2, 127, 124, 1, 127, 3, 2, 1, 0, 7, 5, 1, 1, 102, 0, 0, 10, 6, 1, 4, 0, 32, 0, 11))).exports.f; // f(int, double): int
    const eight = Array.from({ length: 8 }, (_, i) => ({ at: i, target: null }));
    const sends = {
        struct: { type: 4, values: { cell: { x: 3, y: 4, offset: { x: 1, y: 2, z: 3 } } }, size: 20, calls: 8 }, // Begin, the field, into the struct, three values, out, end
        structList8: { type: 7, values: { aims: eight }, size: 180, calls: 37 }, // ...and into, two values and out for each of eight
        text: { type: 9, values: { label: 'a player\'s name' }, size: 36, calls: 4 }, // Without the text's own copy into the program
    };
    for (const [name, { type, values, size, calls }] of Object.entries(sends)) {
        assert.equal(sim.values.write(type, name, values, {}).length, size, name);
        results[`send.${name}`] = measurePerOp(ENTITIES, null, () => {
            for (let i = 0; i < ENTITIES; i++) sink ^= sim.values.write(type, name, values, {}).length;
        });
        results[`send.${name}.${calls}Calls`] = measurePerOp(ENTITIES, null, () => {
            for (let i = 0; i < ENTITIES; i++) for (let c = 0; c < calls; c++) sink ^= nothing(c, i);
        });
    }

    // 6. Handwritten baselines on the exact same packet buffer
    const view = sim.packet.view;
    const cellSec = sim.packet.sections.get(4);
    const { Vec3 } = await import(new URL('../packages/cheetah/dist/index.js', import.meta.url).href);
    results['handwritten.decodeCell'] = measurePerOp(ENTITIES, null, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) {
            const at = cellSec.values + i * cellSec.stride;
            const c = {
                x: view.getInt32(at, true),
                y: view.getInt32(at + 4, true),
                offset: new Vec3(view.getFloat32(at + 8, true), view.getFloat32(at + 12, true), view.getFloat32(at + 16, true)),
            };
            s += c.x;
        }
        sink ^= s;
    });
    results['handwritten.decodeCellFrozen'] = measurePerOp(ENTITIES, null, () => {
        let s = 0;
        for (let i = 0; i < ENTITIES; i++) {
            const at = cellSec.values + i * cellSec.stride;
            const c = Object.freeze({
                x: view.getInt32(at, true),
                y: view.getInt32(at + 4, true),
                offset: new Vec3(view.getFloat32(at + 8, true), view.getFloat32(at + 12, true), view.getFloat32(at + 16, true)),
            });
            s += c.x;
        }
        sink ^= s;
    });
    const cachedCells = Array.from({ length: ENTITIES }, (_, i) => ({
        cell: Object.freeze({ x: i, y: i + 1, offset: new Vec3(i * 0.5, 1, -2) }),
    }));
    results['handwritten.cachedRead'] = measurePerOp(ENTITIES * REPEAT_PASSES, null, () => {
        let s = 0;
        for (let p = 0; p < REPEAT_PASSES; p++) {
            for (let i = 0; i < ENTITIES; i++) s += cachedCells[i].cell.x;
        }
        sink ^= s;
    });

    const cpu = os.cpus()[0]?.model?.trim() ?? 'unknown CPU';
    console.log(`struct_read_bench (${cpu}, Node ${process.version}, ${ENTITIES} entities, ${WARMUP} warmup, ${ROUNDS} rounds):`);
    for (const [name, st] of Object.entries(results)) {
        console.log(`  ${name.padEnd(30)} median ${st.median.toFixed(1).padStart(8)} ns  (mean ${st.mean.toFixed(1).padStart(7)} ns, p95 ${st.p95.toFixed(1).padStart(7)} ns, min ${st.min.toFixed(1).padStart(7)} ns)` +
            (st.bytes === undefined ? '' : `  ${st.bytes.toFixed(0)} bytes`));
    }
    if (sink === 0x7fffffff) console.log(sink);
} finally {
    sim.close();
    restoreWindow();
}
