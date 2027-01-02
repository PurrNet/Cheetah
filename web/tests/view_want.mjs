// Unit/integration tests for `purr_page_view_want` + `purr_page_view_again` filtering in `@purrnet/cheetah`
// and `@purrnet/three`.
//
//   node web/tests/view_want.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { Mesh, Scene, Vector3 } from 'three';
import { ensureMockWindow, MockEmbed, TRANSFORM_TYPE, color, grid, int, list, map, matrix, rect, set as setOf, sized, text } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
MockEmbed.stamps = true; // As the program writes its packets

const { Simulation, Simulated, MatchEvent, defineEntity } = await import(
    new URL('../packages/cheetah/dist/index.js', import.meta.url).href
);
const { bindEntity, bindEvent, bindSimulated, FramePacket } = await import(
    new URL('../packages/cheetah/dist/binding.js', import.meta.url).href
);
const { Simulation: ThreeSimulation } = await import(
    new URL('../packages/three/dist/index.js', import.meta.url).href
);

function makeGame(name = 'view-want-test', typesHash = 'hash-v1') {
    return { name, typesHash, runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
}

function comp(game, name) {
    return { kind: 'component', name, game };
}

function single(game, name) {
    return { kind: 'singleton', name, game };
}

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

try {
    await test('model-free rows copy packed vectors and scope reads to the current packet', () => {
        const game = makeGame();
        const schema = { typesHash: game.typesHash, types: [TRANSFORM_TYPE,
            { ...TRANSFORM_TYPE, name: 'Bullet' }, { ...TRANSFORM_TYPE, name: 'Other' },
            { ...TRANSFORM_TYPE, name: 'Packed', size: 12, fields: [TRANSFORM_TYPE.fields[0]] }], enums: [] };
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(3);
            for (const type of [1, 2]) w.writeComponent(type, 40, [0, 2], (v, at, i) => {
                for (let k = 0; k < 3; k++) v.setFloat32(at + 28 + k * 4, i * 10 + k, true);
            });
            w.writeComponent(3, 12, [0, 2], (v, at, i) => {
                for (let k = 0; k < 3; k++) v.setFloat32(at + k * 4, i * 10 + k, true);
            });
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        const bullet = comp(game, 'Bullet');
        try {
            assert.equal(sim.findAll(bullet).count, 0);
            sim.frame();
            const rows = sim.findAll(bullet);
            const dst = new Float32Array(7).fill(-1);
            assert.throws(() => rows.copyTo(dst.subarray(0, 5), 'localScale'), RangeError);
            assert.throws(() => rows.copyTo(dst, 'unknown'), /numeric field/);
            assert.equal(dst[0], -1);
            let escaped;
            rows.read(batch => {
                assert.equal(batch.count, 2);
                escaped = batch.field('localScale');
                assert.equal(escaped(1, 2), 22);
                assert.throws(() => escaped(0, 3), RangeError);
                sim.findAll(comp(game, 'Other'));
                assert.throws(() => escaped(0), /inside read/);
            });
            assert.throws(() => escaped(0), /inside read/);
            assert.equal(rows.copyTo(dst, 'localScale'), 2);
            assert.deepEqual([...dst], [0, 1, 2, 20, 21, 22, -1]);
            const doubles = new Float64Array(6);
            assert.equal(rows.copyTo(doubles, 'localScale'), 2);
            assert.deepEqual([...doubles], [0, 1, 2, 20, 21, 22]);
            assert.equal(sim.findAll(comp(game, 'Packed')).copyTo(dst.subarray(1), 'localPosition'), 2);
            assert.deepEqual([...dst], [0, 0, 1, 2, 20, 21, 22]);
            sim.frame();
            assert.throws(() => rows.copyTo(dst, 'localScale'), /earlier frame/);
        } finally { sim.close(); }
    });

    await test('exact 64-bit word bitmask encoding & zeroed local half across word boundaries (0, 31, 32, 63, 64, 127)', () => {
        const game = makeGame('bitmask-game', 'hash-bitmask');
        // 130 types => words = (130 + 63) >>> 6 = 3 u64 words => 3 * 16 = 48 bytes (bits + local)
        const types = [];
        for (let i = 0; i < 130; i++) {
            if (i === 0) {
                types.push(TRANSFORM_TYPE);
            } else {
                types.push({
                    name: `Comp${i}`,
                    kind: 'component',
                    size: 4,
                    fields: [{ name: 'v', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }],
                });
            }
        }
        const schema = { typesHash: game.typesHash, types, enums: [] };
        const interesting = [31, 32, 63, 64, 127];
        const embed = new MockEmbed({
            schema,
            writeScene: (w) => {
                w.writeEntities(1);
                w.writeComponent(0, 40, [0], (v, at) => { v.setFloat32(at, 1, true); });
                for (const idx of interesting) {
                    w.writeComponent(idx, 4, [0], (v, at) => { v.setInt32(at, idx * 10, true); });
                }
            },
        });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            assert.equal(embed.wantCalls, 1);
            assert.equal(embed.againCalls, 0);
            assert.equal(embed.wantedTypes, 130);
            assert.equal(embed.wantedWords.length, 3);
            assert.equal(embed.lastWantBytes, 48); // 3 u64 match + 3 u64 local
            assert.deepEqual([...embed.lastLocalWords], [0n, 0n, 0n]);
            assert.equal(embed.wantedWords[0], 1n); // Transform (bit 0) only
            assert.equal(embed.wantedWords[1], 0n);
            assert.equal(embed.wantedWords[2], 0n);
            assert.deepEqual(embed.lastSectionsWritten, [0]);

            // Request each boundary index via entities + get; verify exact u64 word & bit + immediate live read!
            for (const idx of interesting) {
                const desc = comp(game, `Comp${idx}`);
                const entities = sim.entities(desc);
                assert.equal(entities.length, 1);
                assert.deepEqual(sim.get(entities[0], desc), { v: idx * 10 });
            }
            assert.equal(embed.wantedWords[0], (1n << 0n) | (1n << 31n) | (1n << 32n) | (1n << 63n));
            assert.equal(embed.wantedWords[1], (1n << 0n) | (1n << 63n)); // 64 -> word 1 bit 0; 127 -> word 1 bit 63
            assert.equal(embed.wantedWords[2], 0n);
            assert.deepEqual([...embed.lastLocalWords], [0n, 0n, 0n]);
        } finally {
            sim.close();
        }
    });

    await test('first sim.get / sim.entities / sim.single triggers view_want + view_again once and excludes unrequested types', () => {
        const game = makeGame('ondemand-game', 'hash-ondemand');
        const schema = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                {
                    name: 'Runner', kind: 'component', size: 8,
                    fields: [
                        { name: 'speed', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                        { name: 'laps', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                    ],
                }, // 1
                {
                    name: 'Health', kind: 'component', size: 8,
                    fields: [
                        { name: 'hp', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                        { name: 'maxHp', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                    ],
                }, // 2
                {
                    name: 'Tally', kind: 'singleton', size: 8,
                    fields: [
                        { name: 'score', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                        { name: 'label', type: 'string', kind: 'text', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                    ],
                }, // 3
                {
                    name: 'UnusedHeavy', kind: 'component', size: 64,
                    fields: [{ name: 'a', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }],
                }, // 4
            ],
            enums: [],
        };
        const Runner = comp(game, 'Runner');
        const Health = comp(game, 'Health');
        const Tally = single(game, 'Tally');

        let tickValue = 0;
        const embed = new MockEmbed({
            schema,
            writeScene: (w) => {
                if (!w.again) tickValue++;
                w.writeEntities(2);
                w.writeComponent(0, 40, [0, 1], (v, at, row) => { v.setFloat32(at, row * 10, true); });
                w.writeComponent(1, 8, [0, 1], (v, at, row) => {
                    v.setFloat32(at, 4 + row, true);
                    v.setInt32(at + 4, tickValue, true);
                });
                w.writeComponent(2, 8, [0, 1], (v, at, row) => {
                    v.setInt32(at, 85 - row * 10, true);
                    v.setInt32(at + 4, 100, true);
                });
                w.writeSingleton(3, 8, (v, at) => {
                    const h = w.internString(`tick-${tickValue}`);
                    v.setInt32(at, tickValue * 100, true);
                    v.setUint32(at + 4, h, true);
                });
                w.writeComponent(4, 64, [0, 1], (v, at) => { v.setInt32(at, 999, true); });
            },
        });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            // Frame 1: only Transform wanted
            sim.frame();
            assert.deepEqual(embed.lastSectionsWritten, [0]);
            assert.equal(embed.wantCalls, 1);
            assert.equal(embed.againCalls, 0);

            // First entities(Runner): triggers view_want + view_again once and returns both runners immediately
            const runners = sim.entities(Runner);
            assert.equal(runners.length, 2);
            assert.equal(embed.wantCalls, 2);
            assert.equal(embed.againCalls, 1);
            assert.deepEqual(sim.get(runners[0], Runner), { speed: 4, laps: 1 });
            assert.equal(embed.wantCalls, 2);
            assert.equal(embed.againCalls, 1);

            // First get(runners[0], Health): triggers view_want + view_again once and returns live Health immediately
            assert.deepEqual(sim.get(runners[0], Health), { hp: 85, maxHp: 100 });
            assert.equal(embed.wantCalls, 3);
            assert.equal(embed.againCalls, 2);
            // Second read of Health: no extra view_want / view_again
            assert.deepEqual(sim.get(runners[1], Health), { hp: 75, maxHp: 100 });
            assert.equal(embed.wantCalls, 3);
            assert.equal(embed.againCalls, 2);

            // First single(Tally) with string field: triggers view_want + view_again once and decodes STRINGS immediately
            assert.deepEqual(sim.single(Tally), { score: 100, label: 'tick-1' });
            assert.equal(embed.wantCalls, 4);
            assert.equal(embed.againCalls, 3);
            assert.ok(!embed.lastSectionsWritten.includes(4), 'UnusedHeavy must remain excluded');

            // Frame 2: Transform, Runner, Health, Tally already included without any view_want or view_again calls
            sim.frame();
            assert.equal(embed.wantCalls, 4);
            assert.equal(embed.againCalls, 3);
            assert.deepEqual(embed.lastSectionsWritten, [0, 1, 2, 3]);
            assert.deepEqual(sim.get(runners[0], Runner), { speed: 4, laps: 2 });
            assert.deepEqual(sim.single(Tally), { score: 200, label: 'tick-2' });
            assert.equal(embed.wantCalls, 4);
            assert.equal(embed.againCalls, 3);
        } finally {
            sim.close();
        }
    });

    await test('@purrnet/three sim.models pre-registers component before frame 1 with zero view_again calls', () => {
        const game = makeGame('three-game', 'hash-three');
        const schema = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                { name: 'Runner', kind: 'component', size: 4, fields: [{ name: 'id', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 1
                { name: 'ServerOnly', kind: 'component', size: 128, fields: [{ name: 'x', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 2
            ],
            enums: [],
        };
        const Runner = comp(game, 'Runner');
        const embed = new MockEmbed({
            schema,
            writeScene: (w) => {
                w.writeEntities(2);
                w.writeComponent(0, 40, [0, 1], (v, at, row) => {
                    v.setFloat32(at, (row + 1) * 5, true);
                    v.setFloat32(at + 4, 2, true);
                    v.setFloat32(at + 8, -3, true);
                    v.setFloat32(at + 24, 1, true); // qw = 1
                    v.setFloat32(at + 28, 1, true);
                    v.setFloat32(at + 32, 1, true);
                    v.setFloat32(at + 36, 1, true);
                });
                w.writeComponent(1, 4, [0, 1], (v, at, row) => { v.setInt32(at, row + 10, true); });
                w.writeComponent(2, 128, [0, 1], (v, at) => { v.setInt32(at, 42, true); });
            },
        });
        const scene = new Scene();
        const sim = ThreeSimulation.create(game, embed.page(), schema, { scene });
        try {
            sim.models(Runner, () => new Mesh());
            sim.frame();
            assert.equal(embed.wantCalls, 1);
            assert.equal(embed.againCalls, 0);
            assert.deepEqual(embed.lastSectionsWritten, [0, 1]);
            assert.equal(scene.children.length, 2);
            assert.equal(scene.children[0].position.x, 5);
            assert.equal(scene.children[1].position.x, 10);
        } finally {
            sim.close();
        }
    });

    await test('packet rows retain live identities across growth and swaps, never across retirement', () => {
        const game = makeGame();
        const schema = { typesHash: game.typesHash, types: [TRANSFORM_TYPE], enums: [] };
        let ids = [1, 2], local = false;
        const embed = new MockEmbed({
            schema,
            writeScene: w => {
                w.writeEntities(ids.length, i => ({ id: ids[i], flags: local && i === 0 ? 4 : 0 }));
                w.writeComponent(0, 40, ids.map((_, i) => i), () => {});
            },
        });
        const sim = Simulation.create(game, embed.page(), schema, {});
        const packet = sim.packet;
        const scratch = [];
        try {
            sim.frame();
            const [a, b] = packet.entitiesWith(0, scratch);
            ids = [2, 1, 3];
            sim.frame();
            assert.equal(packet.entitiesWith(0, scratch), scratch);
            assert.equal(scratch[0], b);
            assert.equal(scratch[1], a);
            assert.equal(packet.fresh.length, 1);
            const c = scratch[2];
            ids = [2];
            sim.frame();
            assert.deepEqual(packet.entitiesWith(0, scratch), [b]);
            assert.deepEqual(packet.gone, [a, c]);
            ids = [2, 1, 3];
            sim.frame();
            assert.equal(packet.entities[0], b);
            assert.notEqual(packet.entities[1], a);
            assert.notEqual(packet.entities[2], c);
            assert.equal(packet.fresh.length, 2);
            local = true;
            sim.frame();
            assert.equal(b.alive, false);
            assert.equal(packet.entities[0].local, true);
            const old = packet.entities[0];
            assert.equal(packet.parse(null), null);
            assert.equal(old.alive, false);
            assert.deepEqual(packet.entitiesWith(0, scratch), []);
            sim.frame();
            assert.notEqual(packet.entities[0], old);
            assert.equal(packet.fresh.length, 3);
        } finally {
            sim.close();
        }
    });

    await test('unchanged rows read fresh values and follow a parent replaced in the same slot', () => {
        const game = makeGame();
        const schema = { typesHash: game.typesHash, types: [TRANSFORM_TYPE], enums: [] };
        let flags = 0, x = 3;
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(2, row => row ? {} : { flags, parent: 1 });
            w.writeComponent(0, 40, [0], (v, at) => v.setFloat32(at, x, true));
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const packet = sim.packet, [child, parent] = packet.entities;
            assert.equal(child.parent, parent);
            x = 17;
            sim.frame();
            assert.equal(child.alive, true);
            assert.equal(packet.view.getFloat32(packet.valueOf(0, child), true), x);
            assert.equal(child.isOwner, false);
            flags = 1;
            sim.frame();
            assert.equal(child.isOwner, true);
            assert.equal(child.parent, parent);
            packet.renew([parent]); // As Simulation.findTurned does for one that is of another class now
            assert.equal(packet.entities[0], child);
            assert.equal(child.parent, packet.entities[1]);
            assert.equal(parent.alive, false);
            assert.deepEqual(packet.gone, [parent]);
            assert.deepEqual(packet.fresh, [child.parent]);
        } finally { sim.close(); }
    });

    await test('entities keep their objects through any order of rows, as looking each one up by its identity finds them', () => {
        let state = 7;
        const random = n => (state = Math.imul(state ^ state >>> 15, 0x2c1b3c6d) + 0x9e3779b9 >>> 0) % n;
        const packet = new FramePacket();
        const known = new Map(); // The plain way: an entity by its whole identity
        let rows = [], next = 1, lastBytes = '', arrangement = packet.arrangement;
        const parts = {}; // The program's stamps: another number whenever a part's bytes are others, and now and then none
        let stamp = 0;
        const stampOf = (part, bytes) => {
            if (parts[part]?.bytes !== bytes) parts[part] = { bytes, stamp: ++stamp };
            return random(4) ? parts[part].stamp : 0;
        };
        const born = () => ({ words: [next % 50, next % 3, next++ >>> 3, 0xfffffff0 + next % 9], local: random(6) === 0,
                              owner: false, parent: null });
        for (let frame = 0; frame < 3000; frame++) {
            for (let changes = random(4); changes > 0; changes--) {
                const at = random(rows.length + 1), row = rows[at];
                switch (random(7)) {
                    case 0: rows.splice(at, 0, ...Array.from({ length: 1 + random(5) }, born)); break;
                    case 1: rows.splice(at, 1 + random(4)); break;
                    case 2: if (row) rows[at] = rows.pop(); break; // The last in the hole of one that went
                    case 3: if (row) rows.push(...rows.splice(at, 1 + random(3))); break;
                    case 4: if (row) row.owner = !row.owner; break;
                    case 5: if (row) row.parent = rows[random(rows.length)] ?? null; break;
                    case 6: if (random(40) === 0) rows = []; break;
                }
            }
            rows = rows.filter((row, i) => row && rows.indexOf(row) === i);
            for (const row of rows) if (!rows.includes(row.parent)) row.parent = null;
            const having = rows.map((_, i) => i).filter(i => (rows[i].words[0] + (frame >> 6)) % 3);
            const values = 48 + rows.length * 32 + 24 + (having.length * 4 + 7 & ~7);
            const place = random(9) ? 16 : 18; // Not where words are read in place, now and then
            const view = new DataView(new ArrayBuffer(place + values + having.length * 4), place);
            view.setUint32(0, 0x56444954, true);
            view.setUint32(4, 6, true);
            view.setUint32(36, rows.length, true);
            view.setUint32(40, 1, true);
            rows.forEach((row, i) => [...row.words, (row.owner ? 1 : 0) | (row.local ? 4 : 0), 0xffffffff,
                row.parent ? rows.indexOf(row.parent) : 0xffffffff, 0].forEach((word, k) => view.setUint32(48 + i * 32 + k * 4, word, true)));
            [1, 3, having.length, 4, values - 72 - rows.length * 32 + having.length * 4].forEach((word, k) => view.setUint32(48 + rows.length * 32 + k * 4, word, true));
            having.forEach((row, i) => {
                view.setUint32(72 + rows.length * 32 + i * 4, row, true);
                view.setUint32(values + i * 4, row * 3, true);
            });
            const hex = (at, size) => Buffer.from(view.buffer, place + at, size).toString('hex');
            view.setUint32(44, stampOf('entities', hex(48, rows.length * 32)), true);
            view.setUint32(68 + rows.length * 32, stampOf('values', hex(48 + rows.length * 32, view.byteLength - 48 - rows.length * 32)), true);
            const empty = random(200) === 0;
            assert.equal(packet.parse(empty ? null : new Uint8Array(view.buffer, place, view.byteLength)), null);

            const fresh = [], gone = new Set(), here = new Set(), keyOf = row => `${row.local} ${row.words}`;
            // Another entity at the identity of one there was, now and then: of another class (Simulation.findTurned)
            const turned = empty || random(4) ? [] : rows.filter(row => known.has(keyOf(row)) && !random(5));
            if (turned.length) packet.renew(turned.map(row => packet.entities[rows.indexOf(row)]));
            const expected = (empty ? [] : rows).map((row, i) => {
                const key = keyOf(row);
                here.add(key);
                let entity = known.get(key);
                if (turned.includes(row)) {
                    gone.add(entity.object);
                    known.set(key, entity = { object: packet.entities[i] });
                }
                if (!entity) {
                    known.set(key, entity = { object: packet.entities[i] });
                    fresh.push(entity.object);
                }
                return entity;
            });
            for (const row of turned) fresh.push(known.get(keyOf(row)).object);
            for (const [key, entity] of known) if (!here.has(key)) { gone.add(entity.object); known.delete(key); }
            assert.equal(packet.entities.length, expected.length);
            expected.forEach(({ object }, i) => {
                const entity = packet.entities[i], row = rows[i];
                assert.equal(entity, object);
                assert.ok(entity.alive && entity.row === i && entity.local === row.local);
                assert.deepEqual(entity.words, row.words);
                assert.equal(entity.isOwner, row.owner);
                assert.equal(entity.parent, row.parent ? packet.entities[rows.indexOf(row.parent)] : null);
                const value = packet.valueOf(3, entity);
                assert.equal(value < 0 ? -1 : packet.view.getUint32(value, true), having.includes(i) ? i * 3 : -1);
                if (!entity.local) assert.equal(packet.entityOf(...row.words), expected.find((_, j) => !rows[j].local && `${rows[j].words}` === `${row.words}`).object);
            });
            assert.deepEqual(packet.entitiesWith(3, []), empty ? [] : having.map(i => packet.entities[i]));
            assert.deepEqual(packet.fresh, fresh);
            assert.deepEqual(new Set(packet.gone), gone);
            assert.equal(packet.gone.length, gone.size);
            for (const entity of gone) {
                assert.ok(!entity.alive && entity.parent === null && packet.valueOf(3, entity) === -1);
                const now = packet.entityOf(...entity.words);
                if (!entity.local) assert.equal(packet.heardEntity(...entity.words), now ?? entity);
            }
            const bytes = empty ? '' : Buffer.from(view.buffer, place + 48, rows.length * 32).toString('hex');
            assert.equal(packet.arrangement === arrangement, bytes === lastBytes && !turned.length, 'arrangement changes with the entities, and only then');
            arrangement = packet.arrangement;
            lastBytes = bytes;
        }
        const nobody = packet.heardEntity(1, 2, 3, 4);
        assert.equal(nobody.alive, false);
        assert.equal(packet.heardEntity(1, 2, 3, 4), nobody);
    });

    await test('Three.js follows local packet poses through forward parents, movement, detach and reattach', () => {
        const game = makeGame('three-parent', 'hash-parent');
        const schema = { typesHash: game.typesHash, enums: [], types: [
            TRANSFORM_TYPE, ...['Rider', 'Rig'].map(name => ({ name, kind: 'component', size: 4, fields: [] })),
        ] };
        class Rider extends Simulated {}
        bindSimulated(Rider, {
            name: 'Rider', game, component: comp(game, 'Rider'), fields: {}, staticFields: {},
            commands: {}, views: [], heard: [], shown: [],
        });
        const Rig = defineEntity({});
        bindEntity(Rig, { name: 'Rig', game, component: comp(game, 'Rig'), slots: [], views: [] });
        let attached = true, moved = false, reversed = false;
        const embed = new MockEmbed({
            schema,
            writeScene: w => {
                w.writeEntities(2, row => ({ parent: !row && attached ? 1 : row && reversed ? 0 : undefined }));
                w.writeComponent(0, 40, [0, 1], (v, at, row) => {
                    // A quarter turn around Z followed by a half turn. The rig doubles the local X offset.
                    const q = Math.SQRT1_2;
                    const pose = row ? [moved ? 20 : 10, 0, 0, 0, 0, moved ? 1 : q, moved ? 0 : q, 2, 1, 1]
                        : attached ? [3, 0, 0, 0, 0, 0, 1, 1, 1, 1] : [14, 0, 0, 0, 0, 1, 0, 2, 1, 1];
                    pose.forEach((value, i) => v.setFloat32(at + 4 * i, value, true));
                });
                w.writeComponent(1, 4, [0], () => {});
                w.writeComponent(2, 4, [1], () => {});
            },
        });
        const scene = new Scene();
        const sim = ThreeSimulation.create(game, embed.page(), schema, { scene });
        try {
            sim.models(Rider, () => new Mesh());
            sim.models(Rig, () => new Mesh());
            sim.frame();
            const [child] = sim.entities(Rider), [rig] = sim.entities(Rig);
            const mesh = sim.modelOf(child), root = sim.modelOf(rig);
            const check = (x, y) => {
                const expected = new Vector3(x, y, 0);
                assert.ok(mesh.getWorldPosition(new Vector3()).distanceTo(expected) < 1e-5);
                assert.ok(expected.distanceTo(child.position) < 1e-5);
                assert.equal(mesh.position.x, child.localPosition.x);
                assert.equal(mesh.quaternion.z, child.localRotation.z);
                assert.equal(mesh.scale.x, child.localScale.x);
            };
            assert.equal(child.parent, rig);
            assert.equal(mesh.parent, root);
            assert.equal(rig.parent, null);
            assert.equal(rig.localScale.x, 2);
            assert.equal(child.localPosition.x, 3);
            check(10, 6);
            moved = true;
            sim.frame();
            check(14, 0);
            assert.equal(child.rotation.z, 1);
            attached = false;
            sim.frame();
            assert.equal(child.parent, null);
            assert.equal(mesh.parent, scene);
            assert.equal(child.localPosition.x, 14);
            check(14, 0);
            moved = false;
            sim.frame();
            check(14, 0);
            attached = true;
            sim.frame();
            assert.equal(child.parent, rig);
            assert.equal(mesh.parent, root);
            check(10, 6);
            const [rawChild, rawRig] = sim.entities(comp(game, 'Transform'));
            assert.equal(rawChild.parent, rawRig);
            assert.equal(rawChild.localPosition.x, 3);
            assert.throws(() => child.setParent(null), /simulated code/);
            attached = false;
            reversed = true;
            sim.frame();
            assert.equal(child.parent, null);
            assert.equal(rig.parent, child);
            assert.equal(root.parent, mesh);
            assert.equal(mesh.parent, scene);
            reversed = false;
            attached = true;
            sim.frame();
            assert.equal(root.parent, scene);
            assert.equal(mesh.parent, root);
            check(10, 6);
        } finally {
            sim.close();
        }
    });

    await test('Three.js models survive reordered rows, detach on removal and reset on rebirth', () => {
        const game = makeGame('three-order', 'hash-order');
        const schema = {
            typesHash: game.typesHash, enums: [],
            types: [TRANSFORM_TYPE, ...['Runner', 'Sprinter'].map(name => ({ name, kind: 'component', size: 4, fields: [] }))],
        };
        const Runner = comp(game, 'Runner');
        const viewed = [];
        class RunnerClass extends Simulated {
            draw(mesh) { viewed.push(mesh); }
        }
        bindSimulated(RunnerClass, {
            name: 'Runner', game, component: Runner, fields: {}, staticFields: {},
            commands: {}, views: ['draw'], heard: [], shown: [],
        });
        class SprinterClass extends RunnerClass {}
        bindSimulated(SprinterClass, {
            name: 'Sprinter', game, component: comp(game, 'Sprinter'), fields: {}, staticFields: {},
            commands: {}, views: ['draw'], heard: [], shown: [],
        });
        let rows = [0, 1], turned = false;
        const embed = new MockEmbed({
            schema,
            writeScene: w => {
                w.writeEntities(2);
                w.writeComponent(0, 40, [0, 1], (v, at, row) => {
                    v.setFloat32(at, 10 + row, true);
                    v.setFloat32(at + 24, 1, true);
                    for (let j = 28; j < 40; j += 4) v.setFloat32(at + j, 1, true);
                });
                w.writeComponent(1, 4, rows, (v, at, row) => v.setInt32(at, row, true));
                w.writeComponent(2, 4, turned ? [0] : [], () => {});
            },
        });
        const scene = new Scene();
        const sim = ThreeSimulation.create(game, embed.page(), schema, { scene });
        try {
            sim.models(RunnerClass, () => new Mesh());
            sim.frame();
            const [a, b] = scene.children;
            assert.deepEqual(viewed.splice(0), [a, b]);
            a.removeFromParent();
            a.position.x = -1;
            b.rotation.y = 1;
            b.scale.set(2, 2, 2);
            sim.frame();
            assert.deepEqual(viewed.splice(0), [a, b]);
            assert.equal(a.parent, scene);
            assert.equal(a.position.x, 10);
            assert.deepEqual([b.rotation.y, b.quaternion.w, b.scale.x], [0, 1, 1]);
            rows = [1, 0];
            sim.frame();
            assert.deepEqual(viewed.splice(0), [a, b]); // view order is model insertion order
            assert.equal(sim.modelOf(sim.entities(Runner)[0]), b);
            assert.equal(sim.modelOf(sim.entities(Runner)[1]), a);
            rows = [1];
            sim.frame();
            assert.equal(a.parent, null);
            assert.equal(scene.children.length, 1);
            rows = [1, 0];
            sim.frame();
            const restored = sim.modelOf(sim.entities(Runner)[1]);
            assert.notEqual(restored, a);
            turned = true;
            sim.frame();
            assert.equal(restored.parent, null);
            assert.equal(sim.modelOf(sim.entities(Runner)[1]).position.x, 10);
            assert.equal(sim.modelOf(sim.entities(Runner)[0]), b);
            rows = [];
            sim.frame();
            assert.equal(scene.children.length, 0);
        } finally {
            sim.close();
        }
    });

    await test('models given after a frame, and a factory that threw, are shown at the next', () => {
        const game = makeGame('three-late', 'hash-late');
        const schema = { typesHash: game.typesHash, enums: [],
            types: [TRANSFORM_TYPE, ...['Rock', 'Tree'].map(name => ({ name, kind: 'component', size: 4, fields: [] }))] };
        const embed = new MockEmbed({ schema, writeScene: w => {
            w.writeEntities(3);
            w.writeComponent(0, 40, [0, 1, 2], (v, at, row) => v.setFloat32(at, row, true));
            w.writeComponent(1, 4, [0, 2], () => {});
            w.writeComponent(2, 4, [1, 2], () => {});
        } });
        const scene = new Scene();
        const sim = ThreeSimulation.create(game, embed.page(), schema, { scene });
        try {
            sim.models(comp(game, 'Rock'), () => Object.assign(new Mesh(), { name: 'rock' }));
            sim.frame();
            let fails = true;
            sim.models(comp(game, 'Tree'), () => {
                if (fails) throw new Error('not loaded yet');
                return Object.assign(new Mesh(), { name: 'tree' });
            });
            for (let i = 0; i < 2; i++) assert.throws(() => sim.frame(), /not loaded yet/);
            fails = false;
            sim.frame();
            sim.frame();
            assert.deepEqual(scene.children.map(o => [o.name, o.position.x]), [['rock', 0], ['rock', 2], ['tree', 1]]);
        } finally {
            sim.close();
        }
        assert.equal(scene.children.length, 0);
    });

    await test("models are placed in a frame whose own code had the program's memory grow", () => {
        const game = makeGame('grows', 'hash-grows');
        const schema = { typesHash: game.typesHash, enums: [],
            types: [TRANSFORM_TYPE, ...['Rock', 'Tree'].map(name => ({ name, kind: 'component', size: 4, fields: [] }))] };
        let x = 0;
        const embed = new MockEmbed({ schema, writeScene: w => {
            w.writeEntities(2);
            w.writeComponent(0, 40, [0, 1], (v, at, row) => v.setFloat32(at, x + row, true));
            w.writeComponent(1, 4, [0], () => {});
            w.writeComponent(2, 4, [1], () => {});
        } });
        const grow = () => embed.wasmMemory.grow(1); // As sending a command may
        class Rock extends Simulated { static look() { grow(); } }
        bindSimulated(Rock, { game, name: 'Rock', component: comp(game, 'Rock'), statics: null, fields: {}, staticFields: {}, commands: {},
            views: [], staticViews: [{ method: 'look', components: ['Rock'] }], heard: [], shown: [] });
        const scene = new Scene();
        const sim = ThreeSimulation.create(game, embed.page(), schema, { scene });
        try {
            for (const name of ['Rock', 'Tree']) sim.models(comp(game, name), () => { grow(); return new Mesh(); });
            for (x = 5; x < 8; x++) {
                sim.frame();
                assert.deepEqual(scene.children.map(o => o.position.x), [x, x + 1]);
            }
        } finally {
            sim.close();
        }
    });

    await test('a hidden part on a live bundle reads undefined, including after a reveal', () => {
        const game = makeGame('cards', 'cards-hidden');
        class Ballot extends Simulated {}
        const Seat = defineEntity({ ballot: Ballot });
        const schema = { typesHash: game.typesHash, enums: [], types: [
            { name: 'Seat', kind: 'component', size: 4, fields: [] },
            { name: 'Ballot', kind: 'component', size: 4, fields: [
                { name: 'vote', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
            ] },
        ] };
        bindSimulated(Ballot, { game, name: 'Ballot', component: comp(game, 'Ballot'), statics: null,
            fields: { vote: 'vote' }, staticFields: {}, commands: {}, views: [], heard: [], shown: [] });
        bindEntity(Seat, { game, name: 'Seat', component: comp(game, 'Seat'), views: [],
            slots: [{ key: 'ballot', kind: 'simulated', simulated: Ballot }] });
        let visible = false;
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(1);
            w.writeComponent(0, 4, [0], () => {});
            if (visible) w.writeComponent(1, 4, [0], (v, at) => v.setInt32(at, 0, true));
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            for (visible of [false, true, false]) {
                sim.frame();
                const [seat] = sim.entities(Seat);
                assert.equal(seat.alive, true);
                assert.equal(seat.ballot.vote, visible ? 0 : undefined);
            }
        } finally {
            sim.close();
        }
    });

    for (const vaultFirst of [false, true]) {
        await test(`sibling @local events and changes, ${vaultFirst ? 'Vault' : 'Pilot'} declared first`, () => {
            const game = makeGame('siblings', `siblings-${vaultFirst}`);
            class Pilot extends Simulated {}
            class Vault extends Simulated {}
            const Ship = defineEntity({ pilot: Pilot, vault: Vault });
            const order = vaultFirst ? [Vault, Pilot] : [Pilot, Vault];
            const field = (name, offset = 0) => ({ name, type: 'int', kind: 'int', dim: 1, ref: -1, offset, size: 4, element: 0 });
            const schema = { typesHash: game.typesHash, enums: [], types: [
                ...order.map(c => ({ name: c.name, kind: 'component', size: 4, fields: [field('score')] })),
                { name: 'Ship', kind: 'component', size: 4, fields: [] },
                { name: 'Hit', kind: 'event', size: 4, fields: [field('damage')] },
                ...order.map(c => ({ name: `Changed<${c.name}.score>`, kind: 'event', size: 8, fields: [field('old'), field('value', 4)] })),
            ] };
            const calls = [];
            for (const c of order) {
                const heard = [];
                for (const verified of [false, true]) {
                    for (const changed of [false, true]) {
                        const method = (changed ? 'changed' : 'hit') + (verified ? 'Confirmed' : '');
                        const event = changed ? `Changed<${c.name}.score>` : 'Hit';
                        heard.push({ method, event, verified, isStatic: false, ...(changed && { changedParams: 2 }) });
                        c.prototype[method] = function (a, b) {
                            calls.push({ self: this, method, args: changed ? [a, b] : [a.damage] });
                        };
                    }
                }
                bindSimulated(c, { game, name: c.name, component: comp(game, c.name), statics: null,
                    fields: { score: 'score' }, staticFields: {}, commands: {}, views: [], heard, shown: [] });
            }
            bindEntity(Ship, { game, name: 'Ship', component: comp(game, 'Ship'), views: [],
                slots: Object.entries(Ship.components).map(([key, simulated]) => ({ key, kind: 'simulated', simulated })) });
            let verified = false, gone = false;
            const embed = new MockEmbed({ schema, writeScene(w) {
                w.writeEntities(gone ? 0 : 2);
                if (gone) {
                    w.writeEvents([{ type: 3, target: [1, 0, 1, 0], verified: true, size: 4 }]);
                    return;
                }
                for (const [i, c] of order.entries()) {
                    w.writeComponent(i, 4, c === Pilot ? [0, 1] : [0], (v, at) => v.setInt32(at, i + 10, true));
                }
                w.writeComponent(2, 4, [0], () => {});
                w.writeEvents([3, 4, 5, 3].map((type, i) => ({
                    type, target: [1, 0, i === 3 ? 2 : 1, 0], predicted: !verified, verified, size: 8,
                    write(v, at) { v.setInt32(at, 7, true); v.setInt32(at + 4, type + 6, true); },
                })));
            } });
            const sim = Simulation.create(game, embed.page(), schema, {});
            try {
                let first;
                for (verified of [false, true]) {
                    sim.frame();
                    assert.equal(embed.hearsVerified, 1); // So the match keeps what they hear for a page that falls far behind
                    const [ship] = sim.entities(Ship);
                    first ??= ship;
                    const suffix = verified ? 'Confirmed' : '';
                    assert.equal(calls.length, 5);
                    for (const [i, c] of order.entries()) {
                        const self = c === Pilot ? ship.pilot : ship.vault;
                        assert.equal(self, sim.entities(c)[0]);
                        assert.equal(self, c === Pilot ? first.pilot : first.vault);
                        assert.deepEqual(calls.filter(call => call.self === self).map(call => [call.method, call.args]),
                            [['hit' + suffix, [7]], ['changed' + suffix, [7, 10 + i]]]);
                    }
                    assert.equal(calls[4].self, sim.entities(Pilot)[1]);
                    calls.length = 0;
                }
                gone = true;
                sim.frame();
                assert.equal(calls.length, 2);
                assert.ok(calls.some(call => call.self === first.pilot));
                assert.ok(calls.some(call => call.self === first.vault));
            } finally { sim.close(); }
        });
    }

    await test('bound TypeScript enums use numbers for fields, changes and commands while raw descriptors use names', () => {
        const game = makeGame('enums', 'hash-enums');
        const field = (name, offset = 0) => ({ name, type: 'Route', kind: 'enum', dim: 1, ref: -1, offset, size: 4, element: 0 });
        const schema = { typesHash: game.typesHash, enums: [{ name: 'Route', size: 4, members: ['Reverse', 'Fast'], values: [-1, 5] }],
            types: [
                { name: 'Convoy', kind: 'component', size: 4, fields: [field('route')] },
                { name: 'ConvoyStatics', kind: 'singleton', size: 4, fields: [field('route')] },
                { name: 'Changed<Convoy.route>', kind: 'event', size: 8, fields: [field('old'), field('value', 4)] },
                { name: 'Convoy_drive', kind: 'command', size: 4, fields: [field('route')] },
            ] };
        const component = comp(game, 'Convoy'), statics = single(game, 'ConvoyStatics');
        const command = { name: 'Convoy_drive', kind: 'command', perEntity: true, game };
        const changes = [], sent = [];
        class Convoy extends Simulated {
            changed(old, value) { changes.push([old, value]); }
        }
        bindSimulated(Convoy, { game, name: 'Convoy', component, statics, fields: { route: 'route' },
            staticFields: { route: 'route' }, commands: { drive: { command, values: { route: 'route' } } },
            views: [], shown: [], heard: [{ event: 'Changed<Convoy.route>', method: 'changed', changedParams: 2,
                verified: true, isStatic: false }] });
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(1);
            w.writeComponent(0, 4, [0], (v, at) => v.setInt32(at, 5, true));
            w.writeSingleton(1, 4, (v, at) => v.setInt32(at, -1, true));
            w.writeEvents([{ type: 2, verified: true, target: [1, 0, 1, 0], size: 8,
                write(v, at) { v.setInt32(at, -1, true); v.setInt32(at + 4, 5, true); } }]);
        } });
        const page = embed.page();
        page.exports().purr_page_command = (_type, _b0, _b1, _l0, _l1, at) => {
            sent.push(new DataView(page.memory().buffer).getInt32(at, true));
            return 1;
        };
        const sim = Simulation.create(game, page, schema, {});
        try {
            sim.frame();
            const [convoy] = sim.entities(Convoy);
            assert.deepEqual(changes, [[-1, 5]]);
            assert.equal(convoy.route, 5);
            assert.equal(Convoy.route, -1);
            assert.equal(sim.get(convoy, Convoy).route, 5);
            assert.equal(sim.get(convoy, component).route, 'Fast');
            assert.equal(sim.single(statics).route, 'Reverse');
            convoy.drive(-1);
            sim.send(command, { route: 'Fast' }, convoy);
            assert.deepEqual(sent, [-1, 5]);
        } finally { sim.close(); }
    });

    await test('a static command is called on its class or one below it, in the one match of its game', () => {
        const game = makeGame('static-command', 'hash-static-command');
        const schema = { typesHash: game.typesHash, enums: [], types: [
            { name: 'Score', kind: 'component', size: 4, fields: [] },
            { name: 'Score_add', kind: 'command', size: 4, fields: [{ name: 'n', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] },
        ] };
        const command = { name: 'Score_add', kind: 'command', perEntity: false, game };
        class Score extends Simulated {}
        class Bonus extends Score {}
        bindSimulated(Score, { game, name: 'Score', component: comp(game, 'Score'), statics: null, fields: {}, staticFields: {},
            commands: { add: { command, values: { n: 'n' } } }, views: [], shown: [], heard: [] });
        const sent = [], refused = (what, call, message) => assert.throws(call, e => e.code === 'PWB0013' && message.test(e.message), what);
        const start = () => {
            const embed = new MockEmbed({ schema, writeScene(w) { w.writeEntities(0); } }), page = embed.page();
            page.exports().purr_page_command = (_type, b0, b1, l0, l1, at) => {
                sent.push([b0, b1, l0, l1, new DataView(page.memory().buffer).getInt32(at, true)]);
                return 1;
            };
            return Simulation.create(game, page, schema, {});
        };
        refused('no match', () => Score.add(5), /Score\.add needs a running match/);
        const sim = start();
        try {
            Score.add(5);
            Bonus.add(6);
            assert.deepEqual(sent, [[0, 0, 0, 0, 5], [0, 0, 0, 0, 6]]);
            refused('the sender', () => Score.add(5, 1), /Score\.add takes n, not 2 values.*sender\?: Sender/);
            const other = start();
            try {
                refused('two matches', () => Score.add(7), /sim\.send\(Score_add/);
                assert.equal(sent.length, 2);
            } finally { other.close(); }
        } finally { sim.close(); }
    });

    await test('bound Simulated class includes component & heard/shown events and triggers view_again on static/owner/event-hearer reads', () => {
        const game = makeGame('simulated-game', 'hash-simulated');
        const schema = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                { name: 'Owner', kind: 'component', size: 4, fields: [{ name: 'player', type: 'uint', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 1
                { name: 'Hero', kind: 'component', size: 4, fields: [{ name: 'hp', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 2
                { name: 'HeroStatics', kind: 'singleton', size: 4, fields: [{ name: 'total', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 3
                { name: 'Hit', kind: 'event', size: 4, fields: [{ name: 'damage', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 4
                { name: 'HeroShown0', kind: 'event', size: 20, fields: [
                    { name: 'self', type: 'Entity', kind: 'entity', dim: 1, ref: -1, offset: 0, size: 16, element: 0 },
                    { name: 'note', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 16, size: 4, element: 0 },
                ] }, // 5
                { name: 'Armor', kind: 'component', size: 4, fields: [{ name: 'value', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 6
            ],
            enums: [],
        };
        const HeroComp = comp(game, 'Hero');
        const HeroStatics = single(game, 'HeroStatics');
        const Armor = comp(game, 'Armor');

        class Hit extends MatchEvent { damage = 0; }
        bindEvent(Hit, { name: 'Hit', game, fields: { damage: 'damage' } });

        const log = [];
        let simRef = null;
        class Hero extends Simulated {
            onHit(hit) {
                // Trigger view_again on an unrequested component right inside an @on @local hearer!
                const armor = simRef.get(this, Armor);
                log.push(`hit:${hit.damage}:armor:${armor?.value}`);
            }
            /** Hears the same event after its packet was written again: read where the event is now. */
            onHitToo(hit) {
                assert.ok(hit instanceof Hit && Object.isFrozen(hit));
                log.push(`too:${JSON.stringify(hit)}`);
            }
            shown0(captured) {
                log.push(`shown:${captured.note}:hp:${this.hp}`);
            }
        }
        bindSimulated(Hero, {
            name: 'Hero',
            game,
            component: HeroComp,
            statics: HeroStatics,
            fields: { hp: 'hp' },
            staticFields: { total: 'total' },
            commands: {},
            views: [],
            heard: ['onHit', 'onHitToo'].map(method => ({ event: 'Hit', method, eventParam: true, isStatic: false, verified: false })),
            shown: [{ event: 'HeroShown0', method: 'shown0', isStatic: false, verified: false }],
        });

        const embed = new MockEmbed({
            schema,
            writeScene: (w) => {
                w.writeEntities(1);
                w.writeComponent(0, 40, [0], () => {});
                w.writeComponent(1, 4, [0], (v, at) => { v.setUint32(at, 7, true); });
                w.writeComponent(2, 4, [0], (v, at) => { v.setInt32(at, 95, true); });
                w.writeSingleton(3, 4, (v, at) => { v.setInt32(at, 3, true); });
                w.writeComponent(6, 4, [0], (v, at) => { v.setInt32(at, 50, true); });
                // Emit Hit first, then HeroShown0 second: Hit's hearer triggers view_again (shifting EVENTS offset!),
                // and HeroShown0 MUST still decode cleanly from the refreshed packet!
                w.writeEvents([
                    { type: 4, predicted: true, verified: false, target: [1, 0, 1, 0], size: 4, write: (v, at) => v.setInt32(at, 12, true) },
                    { type: 5, predicted: true, verified: false, target: [0, 0, 0, 0], size: 20, write: (v, at) => {
                        v.setUint32(at, 1, true); v.setUint32(at + 4, 0, true); v.setUint32(at + 8, 1, true); v.setUint32(at + 12, 0, true);
                        v.setInt32(at + 16, 77, true);
                    } },
                ]);
            },
        });
        const sim = Simulation.create(game, embed.page(), schema, {});
        simRef = sim;
        try {
            sim.frame();
            // Both events fired, and Hit's hearer got live Armor (50) immediately via view_again while HeroShown0 survived the reread!
            assert.deepEqual(log, ['hit:12:armor:50', 'too:{"damage":12}', 'shown:77:hp:95']);
            assert.equal(embed.againCalls, 1); // Armor only

            // Reading static field Hero.total triggers view_again for HeroStatics (index 3)
            assert.equal(Hero.total, 3);
            assert.equal(embed.againCalls, 2);

            // Reading hero.owner triggers view_again for Owner (index 1)
            const [hero] = sim.entities(Hero);
            assert.equal(hero.owner, 7);
            assert.equal(embed.againCalls, 3);

            // Nothing here waits for confirmation, until something asks to
            assert.equal(embed.hearsVerified, 0);
            const hit = { kind: 'event', name: 'Hit', game };
            sim.on(hit, () => {});
            assert.equal(embed.hearsVerified, 0);
            sim.on(hit, () => {}, { verified: true });
            assert.equal(embed.hearsVerified, 1);
        } finally {
            sim.close();
        }
    });

    await test("a struct of the match's reaches the page as a frozen object of its fields, its entities the page's objects", () => {
        const game = makeGame('structs-game', 'hash-structs');
        const f = (name, type, kind, offset, size, more = {}) => ({ name, type, kind, dim: 1, ref: -1, offset, size, element: 0, ...more });
        const schema = { typesHash: game.typesHash, enums: [], types: [
            TRANSFORM_TYPE, // 0
            { name: 'Hero', kind: 'component', size: 24, fields: [f('hp', 'int', 'int', 0, 4), f('aim', 'Aimed', 'struct', 4, 20, { ref: 2 })] }, // 1
            // As a game's TypeScript declares it: type Aimed = { at: i32; target: Hero | null }
            { name: 'Aimed', kind: 'struct', size: 20, fields: [f('at', 'int', 'int', 0, 4), f('target', 'Entity<Hero>', 'entity', 4, 16)] }, // 2
            // A View that read a struct and a list of them: View(() => show(aim, all))
            { name: 'PurrShown_Hero_0', kind: 'event', size: 44, fields: [f('self', 'Entity', 'entity', 0, 16),
                f('a0', 'Aimed', 'struct', 16, 20, { ref: 2 }), f('a1', 'List<Aimed>', 'list', 36, 8, { element: 20, ref: 2 })] }, // 3
        ] };
        const seen = [];
        class Hero extends Simulated {
            shown0(captured) { seen.push(captured); }
        }
        bindSimulated(Hero, { name: 'Hero', game, component: comp(game, 'Hero'), statics: null, fields: { hp: 'hp', aim: 'aim' },
            staticFields: {}, commands: {}, views: [], heard: [],
            shown: [{ event: 'PurrShown_Hero_0', method: 'shown0', isStatic: false, verified: false }] });
        const hero0 = (v, at) => [1, 0, 1, 0].forEach((word, i) => v.setUint32(at + i * 4, word, true));
        const embed = new MockEmbed({ schema, writeScene: w => {
            w.writeEntities(1);
            w.writeComponent(0, 40, [0], () => {});
            w.writeComponent(1, 24, [0], (v, at) => { v.setInt32(at, 95, true); v.setInt32(at + 4, 3, true); hero0(v, at + 8); });
            // Two of them side by side: the first aims at the hero, the second at nothing
            const two = new Uint8Array(40);
            const t = new DataView(two.buffer);
            t.setInt32(0, 5, true);
            hero0(t, 4);
            t.setInt32(20, 6, true);
            const list = w.internBytes(two);
            w.writeEvents([{ type: 3, predicted: true, verified: false, target: [0, 0, 0, 0], size: 44, write: (v, at) => {
                hero0(v, at);
                v.setInt32(at + 16, 4, true);
                hero0(v, at + 20);
                v.setUint32(at + 36, list, true);
            } }]);
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const [hero] = sim.entities(Hero);
            assert.equal(seen.length, 1);
            const { a0, a1 } = seen[0];
            assert.equal(a0.at, 4);
            assert.equal(a0.target, hero, "the struct's entity is the Hero the page has");
            assert.deepEqual(a1.map(aimed => [aimed.at, aimed.target]), [[5, hero], [6, null]]);
            assert.ok(Object.isFrozen(a0) && Object.isFrozen(a1) && Object.isFrozen(a1[0]));
            // A simulated field that is one: read, never written
            assert.equal(hero.aim.at, 3);
            assert.equal(hero.aim.target, hero);
            assert.deepEqual(Object.keys(hero.aim), ['at', 'target']);
            assert.throws(() => { hero.aim.at = 9; }, TypeError);
            assert.equal(hero.aim.at, 3);
        } finally {
            sim.close();
        }
    });

    await test('hot-reload / gameHash layout change resets and remaps bitset to new schema indices', () => {
        const game = makeGame('reload-game', 'hash-reload');
        const schemaV1 = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                { name: 'Runner', kind: 'component', size: 4, fields: [{ name: 'speed', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 1
                { name: 'Unused', kind: 'component', size: 4, fields: [{ name: 'x', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 2
            ],
            enums: [],
        };
        // In v2, Runner moves from index 1 -> index 2, Unused moves from 2 -> 1!
        const schemaV2 = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                { name: 'Unused', kind: 'component', size: 4, fields: [{ name: 'x', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 1
                { name: 'Runner', kind: 'component', size: 4, fields: [{ name: 'speed', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 2
            ],
            enums: [],
        };
        const Runner = comp(game, 'Runner');
        let version = 1;
        const embed = new MockEmbed({
            schema: schemaV1,
            gameHash: 0x1111n,
            writeScene: (w) => {
                w.writeEntities(1);
                w.writeComponent(0, 40, [0], () => {});
                if (version === 1) {
                    w.writeComponent(1, 4, [0], (v, at) => { v.setInt32(at, 11, true); });
                    w.writeComponent(2, 4, [0], (v, at) => { v.setInt32(at, 99, true); });
                } else {
                    w.writeComponent(1, 4, [0], (v, at) => { v.setInt32(at, 99, true); });
                    w.writeComponent(2, 4, [0], (v, at) => { v.setInt32(at, 22, true); });
                }
            },
        });
        const sim = Simulation.create(game, embed.page(), schemaV1, {});
        try {
            sim.frame();
            const [e] = sim.entities(Runner);
            assert.deepEqual(sim.get(e, Runner), { speed: 11 });
            assert.deepEqual(embed.lastSectionsWritten, [0, 1]);

            // Hot-reload to v2 (different gameHash, swapped type indices)
            version = 2;
            embed.setLayout(schemaV2, 0x2222n);
            const wantsBefore = embed.wantCalls;
            sim.frame();
            // Frame with new gameHash: embed sent everything, Simulation detected hash change, remapped Runner -> 2, and re-sent view_want
            assert.equal(embed.wantCalls, wantsBefore + 1);
            assert.equal(embed.wantedHash, 0x2222n);
            assert.equal(embed.wantedWords[0], (1n << 0n) | (1n << 2n)); // Transform (0) + Runner (2), NOT Unused (1)
            assert.deepEqual(sim.get(e, Runner), { speed: 22 });

            // Next frame is filtered again using the new layout
            sim.frame();
            assert.deepEqual(embed.lastSectionsWritten, [0, 2]);
            assert.deepEqual(sim.get(e, Runner), { speed: 22 });
        } finally {
            sim.close();
        }
    });

    await test('setViewWant(false/true) toggles filtering cleanly and missing exports fall back safely', () => {
        const game = makeGame('toggle-game', 'hash-toggle');
        const schema = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                { name: 'Extra', kind: 'component', size: 4, fields: [{ name: 'v', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }, // 1
            ],
            enums: [],
        };
        const embed = new MockEmbed({
            schema,
            writeScene: (w) => {
                w.writeEntities(1);
                w.writeComponent(0, 40, [0], () => {});
                w.writeComponent(1, 4, [0], (v, at) => { v.setInt32(at, 7, true); });
            },
        });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            assert.deepEqual(embed.lastSectionsWritten, [0]);
            sim.setViewWant(false);
            assert.deepEqual(embed.lastSectionsWritten, [0, 1]);
            sim.setViewWant(true);
            assert.deepEqual(embed.lastSectionsWritten, [0]);
        } finally {
            sim.close();
        }

        // Missing purr_page_view_want / purr_page_view_again: falls back cleanly without throwing
        const oldEmbed = new MockEmbed({
            schema,
            writeScene: (w) => {
                w.writeEntities(1);
                w.writeComponent(0, 40, [0], () => {});
                w.writeComponent(1, 4, [0], (v, at) => { v.setInt32(at, 55, true); });
            },
        });
        oldEmbed.exposeViewWant = false;
        oldEmbed.exposeViewAgain = false;
        const oldSim = Simulation.create(game, oldEmbed.page(), schema, {});
        try {
            oldSim.frame();
            const Extra = comp(game, 'Extra');
            const [e] = oldSim.entities(Extra);
            assert.deepEqual(oldSim.get(e, Extra), { v: 55 });
        } finally {
            oldSim.close();
        }
    });

    await test("a component's local part is asked for by the component, which is what the packet has or hasn't", () => {
        const game = makeGame('local-part', 'hash-local-part');
        const float = name => ({ name, type: 'float', kind: 'float', dim: 1, ref: -1, offset: 0, size: 4, element: 0 });
        const schema = { typesHash: game.typesHash, enums: [], types: [
            { name: 'Lamp', kind: 'component', size: 4, fields: [float('power')], local: 1 },
            { name: 'Lamp.local', kind: 'component', size: 4, fields: [float('glow')] },
            { name: 'Other', kind: 'component', size: 4, fields: [float('power')] },
        ] };
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(1);
            w.writeComponent(2, 4, [0], (v, at) => v.setFloat32(at, 1, true));
            w.writeComponent(0, 4, [0], (v, at) => v.setFloat32(at, 2, true));
            w.writeComponent(1, 4, [0], (v, at) => v.setFloat32(at, 0.5, true), { local: true });
        } });
        const sim = Simulation.create(game, embed.page(), embed.schema, {});
        sim.frame();
        const [lamp] = sim.entities(comp(game, 'Other'));
        assert.equal(sim.componentField(lamp, 'Lamp', 'glow'), 0.5, 'its local field, read before anything else of it');
        assert.equal(sim.componentField(lamp, 'Lamp', 'power'), 2);
        sim.close();
    });

    await test('sim.get reads one field by its name: a component\'s, and a class\'s with those above it', () => {
        const game = makeGame('one-field', 'hash-one-field');
        const f = (name, type, kind, offset, size, more = {}) => ({ name, type, kind, dim: 1, ref: -1, offset, size, element: 0, ...more });
        const schema = { typesHash: game.typesHash, enums: [{ name: 'Mood', size: 4, members: ['Calm', 'Cross'], values: [0, 1] }], types: [
            { name: 'Unit', kind: 'component', size: 44, fields: [f('hp', 'int', 'int', 0, 4), f('in_', 'float', 'float', 4, 4),
                f('aim', 'float3', 'float', 8, 12, { dim: 3 }), f('mood', 'Mood', 'enum', 20, 4),
                f('target', 'Entity<Unit>', 'entity', 24, 16), f('hits', 'List<int>', 'list', 40, 4, { element: 4, is: list(int) })] },
            { name: 'Harvester', kind: 'component', size: 4, fields: [f('carried', 'int', 'int', 0, 4), f('cells', 'Grid2<int>', 'grid', 0, 4, { is: grid(int) })] },
        ] };
        class Unit extends Simulated {}
        const Harvester = class H extends Unit {}; // As a minified build calls it
        const bound = { game, statics: null, staticFields: {}, commands: {}, views: [], heard: [], shown: [] };
        bindSimulated(Unit, { ...bound, name: 'Unit', component: comp(game, 'Unit'),
            fields: { hp: 'hp', in: 'in_', aim: 'aim', mood: 'mood', target: 'target', hits: 'hits' } });
        bindSimulated(Harvester, { ...bound, name: 'Harvester', component: comp(game, 'Harvester'), fields: { carried: 'carried', cells: 'cells' } });
        const component = comp(game, 'Unit'), hits = new Uint8Array(Int32Array.of(4, 7).buffer);
        let hp = 90, both = 2;
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(both);
            const list = w.internBytes(hits);
            w.writeComponent(0, 44, [...Array(both).keys()], (v, at, row) => {
                v.setInt32(at, hp - row, true);
                v.setFloat32(at + 4, 0.5, true);
                [1, 2, 3].forEach((x, i) => v.setFloat32(at + 8 + 4 * i, x, true));
                v.setInt32(at + 20, 1, true);
                [1, 0, 1, 0].forEach((word, i) => v.setUint32(at + 24 + i * 4, word, true)); // The first entity
                v.setUint32(at + 40, list, true);
            });
            w.writeComponent(1, 4, [0], (v, at) => v.setInt32(at, 12, true));
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const units = sim.entities(component), [first, second] = units, harvester = sim.entities(Harvester)[0];
            const asked = embed.againCalls;
            assert.equal(sim.get(first, component, 'hp'), 90);
            assert.equal(embed.againCalls, asked, 'the packet has Unit already');
            const whole = sim.get(first, component);
            for (const field of ['hp', 'in_', 'aim', 'mood', 'target', 'hits']) {
                assert.deepEqual(sim.get(first, component, field), whole[field], field);
            }
            assert.deepEqual([whole.mood, whole.hits], ['Cross', [4, 7]]);
            // What the page is given is its own, as the whole value's is
            sim.get(first, component, 'hits').push(9);
            assert.deepEqual(sim.get(first, component, 'hits'), [4, 7]);
            // A simulated class: as its object's fields, by their names in TypeScript, and those of the classes above it
            for (const field of ['hp', 'in', 'aim', 'mood', 'target', 'hits', 'carried']) {
                assert.equal(sim.get(harvester, Harvester, field), harvester[field], field);
            }
            assert.deepEqual(['hp', 'in', 'mood', 'carried'].map(field => sim.get(first, Harvester, field)), [90, 0.5, 1, 12]);
            assert.equal(sim.get(first, Harvester, 'target'), harvester);
            assert.deepEqual(sim.get(harvester, Harvester), { hp: 90, in: 0.5, aim: whole.aim, mood: 1, target: harvester, hits: [4, 7], carried: 12 });
            // The one the page isn't given says so when it's read, there and on the object
            for (const read of [() => sim.get(harvester, Harvester).cells, () => harvester.cells]) {
                assert.throws(read, error => error.code === 'PWB0076' && error.message.includes("Harvester's cells is a Grid2<int>, which the page isn't given"));
            }
            // An entity without it, a new frame, and one that's gone
            assert.equal(sim.get(second, Harvester, 'carried'), undefined);
            assert.equal(sim.get(second, Harvester), undefined);
            assert.equal(sim.get(second, component, 'hp'), 89);
            hp = 50;
            both = 1;
            sim.frame();
            assert.equal(sim.get(first, component, 'hp'), 50);
            assert.equal(sim.get(second, component, 'hp'), undefined);
            // Refused, with what it has
            const refused = (ask, ...said) => assert.throws(ask, error => error.code === 'PWB0006' && said.every(s => error.message.includes(s)));
            refused(() => sim.get(first, component, 'health'), 'get(entity, Unit, "health")', 'It has hp, in_, aim, mood, target, hits.');
            refused(() => sim.get(first, Harvester, 'position'), 'get(entity, Harvester, "position"): Harvester has no', 'It has hp, in, aim, mood, target, hits, carried.', 'sim.entities(Harvester)');
            refused(() => sim.get(first, Harvester, 'cells'), 'no such field the page can read');
            assert.throws(() => sim.get({}, component, 'hp'), error => error.code === 'PWB0012' && error.message.includes('get(entity, Unit, "hp")'));
        } finally { sim.close(); }
        assert.throws(() => sim.get({}, component, 'hp'));
    });

    await test('a value of a section the program says is the last one\'s stays the object it was, until an entity it names is gone', () => {
        const game = makeGame('stamps', 'hash-stamps');
        const vec = { name: 'home', type: 'float3', kind: 'float', dim: 3, ref: -1, offset: 0, size: 12, element: 0 };
        const mate = { name: 'mate', type: 'Entity', kind: 'entity', dim: 1, ref: -1, offset: 16, size: 16, element: 0 };
        const schema = { typesHash: game.typesHash, enums: [], types: [{ name: 'Bird', kind: 'component', size: 32, fields: [vec, mate] }] };
        class Bird extends Simulated {}
        bindSimulated(Bird, { game, name: 'Bird', component: comp(game, 'Bird'), statics: null, fields: { home: 'home', mate: 'mate' },
            staticFields: {}, commands: {}, views: [], heard: [], shown: [] });
        let there = 2, x = 5;
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(there);
            w.writeComponent(0, 32, [0], (v, at) => {
                v.setFloat32(at, x, true);
                v.setUint32(at + 16, 1, true); // The second entity: birth 1, lineage 2
                v.setUint32(at + 24, 2, true);
            });
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const [bird] = sim.entities(Bird);
            const { home, mate } = bird;
            assert.deepEqual([home.x, mate.alive], [5, true]);
            sim.frame();
            assert.equal(bird.home, home);
            assert.equal(bird.mate, mate);
            x = 6;
            sim.frame();
            assert.equal(bird.home.x, 6);
            assert.equal(home.x, 5);
            there = 1;
            sim.frame(); // Its own bytes are the last packet's, and what they name is gone
            assert.equal(bird.home.x, 6);
            assert.equal(bird.mate, null);
        } finally {
            sim.close();
        }
    });

    await test('a text in a map, a set or a list of lists that takes another\'s number in the packet is read', () => {
        const game = makeGame('words', 'hash-words');
        const field = (name, type, kind, offset, size, is) => ({ name, type, kind, dim: 1, ref: -1, offset, size, element: is.item.size, is });
        const schema = { typesHash: game.typesHash, enums: [], types: [{ name: 'Words', kind: 'component', size: 72, fields: [
            field('tallies', 'Map<string, int>', 'map', 0, 32, map(text, int)), field('tags', 'Set<string>', 'map', 32, 32, setOf(text)),
            field('lines', 'List<List<string>>', 'list', 64, 8, list(list(text)))] }] };
        class Words extends Simulated {}
        bindSimulated(Words, { game, name: 'Words', component: comp(game, 'Words'), statics: null, staticFields: {}, commands: {}, views: [], heard: [],
            shown: [], fields: { tallies: 'tallies', tags: 'tags', lines: 'lines' } });
        const words = (...all) => new Uint8Array(new Uint32Array(all).buffer);
        let key = 'two', tag = 'two', line = 'three', values = '';
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(1);
            w.writeComponent(0, 72, [0], (v, at) => {
                const text = t => w.internString(t);
                v.setUint32(at, w.internBytes(words(2, 0, text('one'), 0, text(key), 0, 1, 2)), true);
                v.setUint32(at + 32, w.internBytes(words(1, 0, text(tag), 0)), true);
                v.setUint32(at + 64, w.internBytes(words(w.internBytes(words(text('one'), 0)), 0, w.internBytes(words(text('two'), 0, text(line), 0)), 0)), true);
                values = Buffer.from(v.buffer, v.byteOffset + at, 72).toString('hex');
            });
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const [of] = sim.entities(Words), were = values;
            const read = () => [[...of.tallies], [...of.tags], of.lines];
            const holds = () => {
                assert.deepEqual(read(), [[['one', 1], [key, 2]], [tag], [['one'], ['two', line]]]);
                assert.equal(values, were, 'the component itself has the bytes it had');
            };
            holds();
            for (const change of [() => { key = 'six'; }, () => { tag = 'ten'; }, () => { line = 'seven'; }]) {
                change();
                sim.frame();
                holds();
            }
        } finally {
            sim.close();
        }
    });

    await test('a map has its values where they are, whatever its keys are', () => {
        const game = makeGame('palette', 'hash-palette');
        const keys = [color, rect, matrix(2), matrix(3), matrix(4), { ...matrix(3), type: 'double3x3', kind: 'doubleMatrix', size: 72 },
            { ...sized('LocalEntity', 16), kind: 'localEntity' }];
        const field = (is, i) => ({ name: `by${i}`, type: `Map<${is.type}, int>`, kind: 'map', dim: 1, ref: -1, offset: i * 32, size: 32, element: 0, is: map(is, int) });
        const schema = { typesHash: game.typesHash, enums: [], types: [{ name: 'Palette', kind: 'component', size: 32 * keys.length,
            fields: keys.map(field) }] };
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(1);
            w.writeComponent(0, 32 * keys.length, [0], (v, at) => keys.forEach(({ size }, i) => {
                const room = size * 2 + 7 & ~7, bytes = new Uint8Array(8 + room + 8).fill(0x3f), view = new DataView(bytes.buffer); // u32 count, 0, the keys, then the values
                [[0, 2], [4, 0], [8 + room, 70 + i], [12 + room, 80 + i]].forEach(([to, n]) => view.setUint32(to, n, true));
                v.setUint32(at + i * 32, w.internBytes(bytes), true);
            }));
        } });
        const sim = Simulation.create(game, embed.page(), schema, {});
        try {
            sim.frame();
            const Palette = comp(game, 'Palette'), [e] = sim.entities(Palette), palette = sim.get(e, Palette);
            keys.forEach(({ type }, i) => assert.equal([...palette[`by${i}`].values()].at(-1), 80 + i, type));
        } finally {
            sim.close();
        }
    });

    await test('a background frame is read as it ends, and fields after the program\'s memory grew', () => {
        const game = makeGame('bg-frame-game', 'hash-bg-frame');
        const schema = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                {
                    name: 'ConvoyStatics',
                    kind: 'singleton',
                    size: 4,
                    fields: [
                        { name: 'banner', type: 'string', kind: 'text', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                    ],
                }, // 1
                {
                    name: 'Rig',
                    kind: 'component',
                    size: 4,
                    fields: [
                        { name: 'note', type: 'string', kind: 'text', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                    ],
                }, // 2
            ],
            enums: [],
        };
        let bannerText = 'join:#1';
        let noteText = 'init';
        const embed = new MockEmbed({
            schema,
            writeScene: (w) => {
                w.writeEntities(1);
                w.writeComponent(0, 40, [0], () => {});
                w.writeSingleton(1, 4, (v, at) => {
                    v.setUint32(at, w.internString(bannerText), true);
                });
                w.writeComponent(2, 4, [0], (v, at) => {
                    v.setUint32(at, w.internString(noteText), true);
                });
            },
        });
        const page = embed.page();
        const sim = Simulation.create(game, page, schema, {});
        try {
            const ConvoyStatics = single(game, 'ConvoyStatics');
            const Rig = comp(game, 'Rig');
            sim.frame();
            assert.deepEqual(sim.single(ConvoyStatics), { banner: 'join:#1' });
            const [rig] = sim.entities(Rig);
            assert.deepEqual(sim.get(rig, Rig), { note: 'init' });

            // 1. Background heartbeat runs purr_web_frame and invokes sim.backgroundFrame()
            bannerText = 'join:#1,join:#2,scrap:+10,leave:#2,rejoin:#2_extra_long_string_to_grow_packet';
            noteText = 'updated-via-background-callback';
            page.frame();
            sim.backgroundFrame();
            assert.deepEqual(sim.single(ConvoyStatics), { banner: bannerText });
            assert.deepEqual(sim.get(rig, Rig), { note: noteText });

            // 2. The program's memory grows between two frames, so the buffer the packet was read from is empty: its
            //    fields are read where they are now, and nothing the frame said is heard again
            const before = embed.frameCalls, frame = sim.packet.frame;
            embed.wasmMemory.grow(1);
            assert.deepEqual(sim.single(ConvoyStatics), { banner: bannerText });
            embed.wasmMemory.grow(1);
            assert.deepEqual(sim.get(rig, Rig), { note: noteText });
            assert.deepEqual([embed.frameCalls, sim.packet.frame], [before, frame]);
        } finally {
            sim.close();
        }
    });
} finally {
    restoreWindow();
}

console.log(`${passed} passed${process.exitCode ? ', some FAILED' : ''}`);
