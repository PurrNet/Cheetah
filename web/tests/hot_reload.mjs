// Unit & integration tests for Web live world-state hot reload:
// - `sim.saveCheckpoint()` and `sim.loadCheckpoint(bytes)`
// - `LoadOptions.checkpoint` startup restore
// - `await sim.reload(nextGame, nextPage)` live migration across `typesHash` / `gameHash` layout changes
// - `@purrnet/vite`'s `purr:reload` client, the one thing that tells a page of a build: Vite doesn't watch its files
//
//   node web/tests/hot_reload.mjs   (after `npm --prefix web run build`)
import assert from 'node:assert/strict';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { resolveConfig } from 'vite';
import { ensureMockWindow, MockEmbed, pageOver, TRANSFORM_TYPE } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
// The dev console's: a page's shortcuts are saved under its address
globalThis.location ??= { pathname: '/' };
Object.defineProperty(globalThis, 'localStorage', { value: { getItem: () => 'F6 network' }, configurable: true });
globalThis.window.clearTimeout = clearTimeout;

const { Simulation } = await import(
    new URL('../packages/cheetah/dist/index.js', import.meta.url).href
);
const { default: purrVite } = await import(
    new URL('../packages/vite/dist/index.js', import.meta.url).href
);

const CHECKPOINT_OFFSET = 2400, LOADED_OFFSET = 3300; // Inside MockEmbed's unused low memory, up to 4096
const MAGIC = 0x4b444954; // "TIDK"
const encoder = new TextEncoder();
const decoder = new TextDecoder();

/** Encodes a mock binary checkpoint (magic "TIDK" + JSON world payload). */
function encodeCheckpoint(payload) {
    const body = encoder.encode(JSON.stringify(payload));
    const out = new Uint8Array(8 + body.length);
    const view = new DataView(out.buffer);
    view.setUint32(0, MAGIC, true);
    view.setUint32(4, 1, true);
    out.set(body, 8);
    return out;
}

/** Decodes a mock binary checkpoint, returning null on invalid header/bytes. */
function decodeCheckpoint(bytes) {
    if (bytes.byteLength < 8) return null;
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    if (view.getUint32(0, true) !== MAGIC || view.getUint32(4, true) !== 1) return null;
    try {
        return JSON.parse(decoder.decode(bytes.subarray(8)));
    } catch {
        return null;
    }
}

/**
 * Wraps `MockEmbed` with in-memory checkpoint exports (`purr_page_checkpoint_save`, `_size`, `_load`)
 * plus layout-aware field migration matching `purr_embed_checkpoint_save_bytes` / `_load_bytes`.
 */
function makeCheckpointEmbed({ schema, gameHash, initialEntities, migrateEntity, writeEntities }) {
    let entities = initialEntities.map(e => ({ ...e }));
    let savedBytes = new Uint8Array(0);
    let desyncCheck = false;
    let smoothing = 1;
    let lateJoin = null; // As it was last said
    let timeTravelSeconds = 0;
    let loadCalls = 0;
    let saveCalls = 0;
    const consoleTold = []; // Each line of the dev console's, and its mode

    const embed = new MockEmbed({
        schema,
        gameHash,
        writeScene: (w) => {
            if (!w.again) {
                for (const e of entities) {
                    e.x += e.speed;
                    e.score += 1;
                }
            }
            writeEntities(w, entities);
        },
    });

    const basePage = embed.page();
    const baseExports = basePage.exports();
    const exportsObj = {
        ...baseExports,
        purr_page_desync_check(on) {
            desyncCheck = on !== 0;
        },
        purr_page_correction_smoothing(scale) {
            smoothing = scale;
        },
        purr_page_console(line, mode) {
            const bytes = new Uint8Array(embed.wasmMemory.buffer);
            consoleTold.push([decoder.decode(bytes.slice(line, bytes.indexOf(0, line))), mode]);
            return 0;
        },
        purr_page_late_join(how) {
            lateJoin = how;
        },
        purr_page_travel_keep(seconds) {
            timeTravelSeconds = seconds;
        },
        purr_page_checkpoint_save() {
            saveCalls++;
            savedBytes = encodeCheckpoint({
                typesHash: schema.typesHash,
                tick: embed.tick,
                entities: entities.map(e => ({ ...e })),
            });
            new Uint8Array(embed.wasmMemory.buffer, CHECKPOINT_OFFSET, savedBytes.length).set(savedBytes);
            return CHECKPOINT_OFFSET;
        },
        purr_page_checkpoint() {
            return LOADED_OFFSET;
        },
        purr_page_checkpoint_size() {
            return savedBytes.length;
        },
        purr_page_checkpoint_load(ptr, size) {
            loadCalls++;
            const raw = new Uint8Array(embed.wasmMemory.buffer).slice(ptr, ptr + size);
            const parsed = decodeCheckpoint(raw);
            if (!parsed || !Array.isArray(parsed.entities)) {
                new Uint8Array(embed.wasmMemory.buffer, LOADED_OFFSET + 276, 512).set(encoder.encode("the checkpoint isn't one\0")); // purr_embed_checkpoint.said
                return 0;
            }
            embed.tick = parsed.tick;
            entities = parsed.entities.map(e => (migrateEntity ? migrateEntity(e, parsed.typesHash) : { ...e }));
            return 1;
        },
    };

    return {
        embed,
        page: pageOver(exportsObj, basePage.frame),
        get entities() { return entities; },
        get desyncCheck() { return desyncCheck; },
        get smoothing() { return smoothing; },
        consoleTold,
        get lateJoin() { return lateJoin; },
        get timeTravelSeconds() { return timeTravelSeconds; },
        get loadCalls() { return loadCalls; },
        get saveCalls() { return saveCalls; },
    };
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
    await test('saveCheckpoint() and loadCheckpoint() round-trip match tick and entity state', () => {
        const game = { name: 'hr-game', typesHash: 'hash-v1', runtime: 'purr.js', program: { url: 'game-v1.wasm', size: 100 }, pack: null, flags: [] };
        const Runner = { kind: 'component', name: 'Runner', game };
        const schema = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                {
                    name: 'Runner', kind: 'component', size: 8,
                    fields: [
                        { name: 'speed', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                        { name: 'score', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                    ],
                }, // 1
            ],
            enums: [],
        };
        const runtime = makeCheckpointEmbed({
            schema,
            gameHash: 0x1001n,
            initialEntities: [{ x: 0, speed: 2.5, score: 10 }],
            writeEntities(w, list) {
                w.writeEntities(list.length);
                w.writeComponent(0, 40, [0], (v, at) => { v.setFloat32(at, list[0].x, true); });
                w.writeComponent(1, 8, [0], (v, at) => {
                    v.setFloat32(at, list[0].speed, true);
                    v.setInt32(at + 4, list[0].score, true);
                });
            },
        });

        const sim = Simulation.create(game, runtime.page, schema, {});
        try {
            for (let i = 0; i < 4; i++) sim.frame();
            const [runner] = sim.entities(Runner);
            assert.equal(runtime.embed.tick, 4);
            assert.deepEqual(sim.get(runner, Runner), { speed: 2.5, score: 14 });

            const checkpoint = sim.saveCheckpoint();
            assert.ok(checkpoint instanceof Uint8Array && checkpoint.byteLength > 8);
            assert.equal(runtime.saveCalls, 1);

            // Advance 3 more frames, then restore the checkpoint
            for (let i = 0; i < 3; i++) sim.frame();
            assert.equal(runtime.embed.tick, 7);
            assert.deepEqual(sim.get(runner, Runner), { speed: 2.5, score: 17 });

            assert.equal(sim.loadCheckpoint(checkpoint), true);
            assert.equal(runtime.loadCalls, 1);
            assert.equal(runtime.embed.tick, 4);

            // Next frame advances cleanly from tick 4 -> 5 with score 14 -> 15
            sim.frame();
            assert.equal(runtime.embed.tick, 5);
            assert.deepEqual(sim.get(runner, Runner), { speed: 2.5, score: 15 });

            // Empty and corrupt buffers are refused cleanly
            assert.equal(sim.loadCheckpoint(new Uint8Array(0)), false);
            const warned = [], warn = console.warn;
            console.warn = text => warned.push(text);
            try {
                assert.equal(sim.loadCheckpoint(new Uint8Array([1, 2, 3, 4])), false);
            } finally {
                console.warn = warn;
            }
            assert.deepEqual(warned, ["purr: the checkpoint isn't one."]); // In the program's own words
        } finally {
            sim.close();
        }
    });

    await test('LoadOptions.checkpoint restores saved world on Simulation.create startup', () => {
        assert.ok(Simulation.optionNames.includes('checkpoint'));
        const game = { name: 'hr-startup', typesHash: 'hash-s1', runtime: 'purr.js', program: { url: 'game.wasm', size: 100 }, pack: null, flags: [] };
        const Runner = { kind: 'component', name: 'Runner', game };
        const schema = {
            typesHash: game.typesHash,
            types: [
                TRANSFORM_TYPE,
                {
                    name: 'Runner', kind: 'component', size: 8,
                    fields: [
                        { name: 'speed', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                        { name: 'score', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                    ],
                },
            ],
            enums: [],
        };
        const saved = encodeCheckpoint({
            typesHash: game.typesHash,
            tick: 42,
            entities: [{ x: 100, speed: 3, score: 99 }],
        });
        const runtime = makeCheckpointEmbed({
            schema,
            gameHash: 0x2001n,
            initialEntities: [{ x: 0, speed: 1, score: 0 }],
            writeEntities(w, list) {
                w.writeEntities(list.length);
                w.writeComponent(0, 40, [0], (v, at) => { v.setFloat32(at, list[0].x, true); });
                w.writeComponent(1, 8, [0], (v, at) => {
                    v.setFloat32(at, list[0].speed, true);
                    v.setInt32(at + 4, list[0].score, true);
                });
            },
        });

        const sim = Simulation.create(game, runtime.page, schema, { checkpoint: saved });
        try {
            assert.equal(runtime.loadCalls, 1);
            assert.equal(runtime.embed.tick, 42);
            sim.frame();
            const [runner] = sim.entities(Runner);
            assert.equal(runtime.embed.tick, 43);
            assert.deepEqual(sim.get(runner, Runner), { speed: 3, score: 100 });
        } finally {
            sim.close();
        }
    });

    await test('sim.reload() live-migrates world across typesHash/gameHash layout change without page reload', async () => {
        // v1 layout: Transform(0), Runner(1: speed, score), Legacy(2)
        const gameV1 = { name: 'hr-migrate', typesHash: 'hash-v1', runtime: 'purr.js', program: { url: 'game-v1.wasm', size: 100 }, pack: null, flags: [] };
        const RunnerV1 = { kind: 'component', name: 'Runner', game: gameV1 };
        const schemaV1 = {
            typesHash: gameV1.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                {
                    name: 'Runner', kind: 'component', size: 8,
                    fields: [
                        { name: 'speed', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                        { name: 'score', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                    ],
                }, // 1
                {
                    name: 'Legacy', kind: 'component', size: 4,
                    fields: [{ name: 'tag', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }],
                }, // 2
            ],
            enums: [],
        };

        // v2 layout: Transform(0), Scoreboard(1: new singleton), Runner(2: speed, boost [new], score)
        const gameV2 = { name: 'hr-migrate', typesHash: 'hash-v2', runtime: 'purr.js', program: { url: 'game-v2.wasm', size: 120 }, pack: null, flags: [] };
        const RunnerV2 = { kind: 'component', name: 'Runner', game: gameV2 };
        const schemaV2 = {
            typesHash: gameV2.typesHash,
            types: [
                TRANSFORM_TYPE, // 0
                {
                    name: 'Scoreboard', kind: 'singleton', size: 4,
                    fields: [{ name: 'total', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }],
                }, // 1
                {
                    name: 'Runner', kind: 'component', size: 12,
                    fields: [
                        { name: 'speed', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                        { name: 'boost', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                        { name: 'score', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 8, size: 4, element: 0 },
                    ],
                }, // 2
            ],
            enums: [],
        };

        const runtimeV1 = makeCheckpointEmbed({
            schema: schemaV1,
            gameHash: 0xaaaa1111n,
            initialEntities: [{ x: 10, speed: 4, score: 20 }],
            writeEntities(w, list) {
                w.writeEntities(list.length);
                w.writeComponent(0, 40, [0], (v, at) => { v.setFloat32(at, list[0].x, true); });
                w.writeComponent(1, 8, [0], (v, at) => {
                    v.setFloat32(at, list[0].speed, true);
                    v.setInt32(at + 4, list[0].score, true);
                });
            },
        });

        const runtimeV2 = makeCheckpointEmbed({
            schema: schemaV2,
            gameHash: 0xbbbb2222n,
            initialEntities: [{ x: 0, speed: 1, boost: 1.5, score: 0 }],
            migrateEntity(old, fromHash) {
                assert.equal(fromHash, 'hash-v1');
                return { x: old.x, speed: old.speed, boost: 1.5, score: old.score };
            },
            writeEntities(w, list) {
                w.writeEntities(list.length);
                w.writeComponent(0, 40, [0], (v, at) => { v.setFloat32(at, list[0].x, true); });
                w.writeSingleton(1, 4, (v, at) => { v.setInt32(at, list[0].score, true); });
                w.writeComponent(2, 12, [0], (v, at) => {
                    v.setFloat32(at, list[0].speed, true);
                    v.setFloat32(at + 4, list[0].boost, true);
                    v.setInt32(at + 8, list[0].score, true);
                });
            },
        });

        const sim = Simulation.create(gameV1, runtimeV1.page, schemaV1, {
            desyncCheck: true,
            consoleKey: 'F10',
            correctionSmoothing: 2,
            timeTravel: { keepSeconds: 5 },
        });
        assert.equal(runtimeV1.smoothing, 2);
        sim.correctionSmoothing = 0.5;
        assert.equal(runtimeV1.smoothing, 0.5);
        assert.throws(() => { sim.lateJoinLimit = 60; }, /only used with lateJoiners: "checked", and lateJoiners is the game's own setting/);
        assert.throws(() => { sim.lateJoiners = "always"; }, /must be "checked", "always-checked" or "never-checked", not "always"/);
        sim.lateJoiners = "checked";
        assert.equal(runtimeV1.lateJoin, 20);
        assert.throws(() => { sim.lateJoinLimit = 0; }, /whole number of seconds from 1 to 3600, not 0/);
        sim.lateJoinLimit = 60;
        assert.equal(runtimeV1.lateJoin, 60);
        sim.lateJoiners = "never-checked";
        assert.equal(runtimeV1.lateJoin, -2);
        assert.throws(() => { sim.lateJoinLimit = 60; }, /and lateJoiners is "never-checked"/);
        sim.lateJoiners = undefined;
        assert.equal(runtimeV1.lateJoin, 0);
        sim.lateJoiners = "always-checked";
        assert.equal(runtimeV1.lateJoin, -1);
        let listenerTicks = [];
        sim.listen(packet => listenerTicks.push(packet.header?.tick ?? -1));
        try {
            for (let i = 0; i < 10; i++) sim.frame();
            const [entityBefore] = sim.entities(RunnerV1);
            assert.equal(runtimeV1.embed.tick, 10);
            assert.deepEqual(sim.get(entityBefore, RunnerV1), { speed: 4, score: 30 });
            assert.equal(sim.get(entityBefore, RunnerV1, 'score'), 30);

            // Perform live reload into v2 build with different typesHash & gameHash
            const restored = await sim.reload(gameV2, runtimeV2.page);
            assert.equal(restored, true);
            assert.equal(sim.game, gameV2);
            assert.equal(runtimeV1.saveCalls, 1);
            assert.equal(runtimeV2.loadCalls, 1);
            assert.equal(runtimeV2.embed.tick, 10);
            assert.equal(runtimeV2.desyncCheck, true);
            assert.equal(runtimeV2.smoothing, 0.5);
            assert.equal(sim.correctionSmoothing, 0.5);
            assert.equal(runtimeV2.lateJoin, -1);
            // The console's key and shortcuts, which the last program was told too
            assert.deepEqual(runtimeV2.consoleTold, [['', 12], ['F10', 14], ['F6 network', 10], ['', 9]]);
            assert.deepEqual(runtimeV1.consoleTold, runtimeV2.consoleTold);
            assert.equal(runtimeV2.timeTravelSeconds, 5);

            // Wanted bitset remapped Runner from bit 1 -> bit 2 (Transform bit 0 + Runner bit 2 = 0b101 = 5n)
            assert.equal(runtimeV2.embed.wantedWords[0], (1n << 0n) | (1n << 2n));

            // Advance a frame on v2: live tick continues 10 -> 11, same entity identity, migrated fields + new default
            sim.frame();
            assert.equal(runtimeV2.embed.tick, 11);
            assert.equal(listenerTicks[listenerTicks.length - 1], 11);
            const [entityAfter] = sim.entities(RunnerV2);
            assert.strictEqual(entityAfter, entityBefore, 'entity identity preserved across live migration');
            assert.deepEqual(sim.get(entityAfter, RunnerV2), { speed: 4, boost: 1.5, score: 31 });
            // Existing v1 component descriptor from same game also still resolves against the migrated schema
            assert.deepEqual(sim.get(entityAfter, RunnerV1), { speed: 4, boost: 1.5, score: 31 });
            assert.equal(sim.get(entityAfter, RunnerV1, 'score'), 31, 'a field read by its name is where the new build has it');

            // Schema typesHash mismatch is rejected with PWB0007
            const badGame = { ...gameV2, typesHash: 'hash-mismatch' };
            await assert.rejects(() => sim.reload(badGame, runtimeV2.page), /PWB0007/);
        } finally {
            sim.close();
        }
    });

    await test('100 live replacements, refused boots and closing during startup release every owned runtime', async () => {
        const game = { name: 'stress', typesHash: 'stress', runtime: 'purr.js', program: { url: 'stress.wasm', size: 10 } };
        const schema = { typesHash: game.typesHash, types: [TRANSFORM_TYPE], enums: [] };
        const live = new Set();
        let opened = 0, inRoom = false;
        const before = [globalThis.document, globalThis.Purr, globalThis.PURR_FILES];
        globalThis.document = {
            createElement: () => ({ remove() {} }),
            head: { appendChild(element) {
                const config = globalThis.Purr;
                setImmediate(() => {
                    assert.equal(globalThis.Purr, config, 'two scripts raced for the global Purr configuration');
                    const runtime = makeCheckpointEmbed({
                        schema, gameHash: 1n, initialEntities: [], writeEntities(w) { w.writeEntities(0); },
                    });
                    const { exports, memory, frame } = runtime.page;
                    Object.assign(config, pageOver({ ...exports(), purr_page_status() {
                        const at = exports().purr_page_status();
                        new Uint8Array(memory().buffer)[at + 58] = inRoom ? 1 : 0; // The Consensus room every build is in
                        return at;
                    } }, frame), {
                        dispose() { assert.ok(live.delete(config), 'duplicate disposal'); },
                    });
                    opened++;
                    live.add(config);
                    element.onload();
                });
            } },
        };
        let sim;
        try {
            const stale = { ...game, typesHash: 'stale' };
            await assert.rejects(() => Simulation.load(stale), /PWB0007/);
            assert.equal(live.size, 0);
            await assert.rejects(() => Simulation.load(game, { changesOnly: "false" }), /changesOnly.*true or false/);
            sim = await Simulation.load(game, { changesOnly: true });
            for (let i = 0; i < 100; ++i) {
                const old = [...live][0];
                assert.ok(old.arguments.includes("--changes-only"));
                const reload = sim.reload(game);
                sim.frame();
                assert.equal(await reload, true);
                assert.equal(live.has(old), false);
                assert.equal(live.size, 1);
                assert.equal(decodeCheckpoint(sim.saveCheckpoint()).tick, i + 1);
            }
            const good = [...live][0];
            await assert.rejects(() => sim.reload(stale), /PWB0007/);
            assert.deepEqual([...live], [good]);
            assert.deepEqual(await Promise.all([sim.reload(game), sim.reload(game)]), [false, true]);
            assert.deepEqual(await Promise.all([Simulation.hotReload(game), Simulation.hotReload(game)]), [true, true]);
            assert.equal(live.size, 1);
            // In a Consensus room everyone runs the same build: the next one goes in once the page left it
            inRoom = true;
            const [running] = [...live];
            let done = false, waits = 0;
            const said = window.dispatchEvent;
            window.dispatchEvent = event => { waits += event.type === 'purr:waits'; return true; };
            const held = sim.reload(game).then(restored => { done = true; return restored; });
            await new Promise(next => setTimeout(next, 250));
            assert.ok(!done && live.has(running) && waits === 1);
            inRoom = false;
            assert.equal(await held, true);
            assert.ok(!live.has(running) && live.size === 1);
            window.dispatchEvent = said;
            inRoom = true;
            const pending = sim.reload(game);
            await new Promise(next => setTimeout(next, 50));
            sim.close();
            assert.equal(await pending, false);
            sim.close();
            assert.equal(live.size, 0);
            assert.equal(opened, 109);
        } finally {
            sim?.close();
            [globalThis.document, globalThis.Purr, globalThis.PURR_FILES] = before;
        }
    });

    await test('Simulation.hotReload() returns false when no Simulation.load() instance is active', async () => {
        const game = { name: 'idle', typesHash: 'hash-idle', runtime: 'purr.js', program: { url: 'game.wasm', size: 10 }, pack: null, flags: [] };
        assert.equal(await Simulation.hotReload(game), false);
    });

    await test('@purrnet/vite prebundles the injected binding alongside app dependencies on a cold start', async () => {
        const config = await resolveConfig({
            root: fileURLToPath(new URL('./.out/optimizer', import.meta.url)),
            configFile: false, plugins: [purrVite()], optimizeDeps: { include: ['three'] },
        }, 'serve');
        assert.ok(config.optimizeDeps.include.includes('@purrnet/cheetah/binding'));
        assert.ok(config.optimizeDeps.include.includes('three'));
    });

    await test('the input a page set once goes to the build that replaces the running one, as the program keeps it', async () => {
        // The programs lay it out for the build it's in (platform/tests/embed_reload.c): the page only passes it on
        const gameOf = typesHash => ({ name: 'hr-input', typesHash, runtime: 'purr.js', program: { url: 'game.wasm', size: 100 }, pack: null, flags: [] });
        const schemaOf = typesHash => ({
            typesHash, types: [TRANSFORM_TYPE, { name: 'Aim', kind: 'struct', size: 4,
                fields: [{ name: 'yaw', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 0, size: 4, element: 0 }] }], enums: [], input: 1,
        });
        const order = [], again = [];
        const runtimeOf = (schema, kept) => {
            const embed = new MockEmbed({ schema, gameHash: BigInt(schema.typesHash.length), writeScene: w => w.writeEntities(0) });
            const page = embed.page();
            const memory = () => new Uint8Array(page.memory().buffer);
            return {
                ...pageOver({
                    ...page.exports(),
                    purr_page_input_kept() {
                        order.push(`${schema.typesHash} kept`);
                        if (!kept) return 0;
                        memory().set(kept, CHECKPOINT_OFFSET);
                        return CHECKPOINT_OFFSET;
                    },
                    purr_page_input_kept_size: () => kept?.length ?? 0,
                    purr_page_input_again(at, size) {
                        order.push(`${schema.typesHash} again`);
                        again.push([...memory().slice(at, at + size)]);
                        return 1;
                    },
                }, page.frame),
                dispose() { order.push(`${schema.typesHash} gone`); page.dispose?.(); },
            };
        };
        const s1 = schemaOf('in-1'), s2 = schemaOf('in-2'), s3 = schemaOf('in-3');
        const sim = Simulation.create(gameOf('in-1'), runtimeOf(s1, [1, 2, 3, 250]), s1, {});
        try {
            await sim.reload(gameOf('in-2'), runtimeOf(s2, null));
            assert.deepEqual(again, [[1, 2, 3, 250]]);
            assert.deepEqual(order.filter(what => what !== 'in-1 gone'), ['in-1 kept', 'in-2 again']);
            if (order.includes('in-1 gone')) assert.ok(order.indexOf('in-1 kept') < order.indexOf('in-1 gone'), 'read before its program ends');
            // One that has set none has none to pass on
            await sim.reload(gameOf('in-3'), runtimeOf(s3, null));
            assert.equal(again.length, 1);
        } finally {
            sim.close();
        }
    });

    await test('@purrnet/vite wires the purr:reload client, and has Vite leave what purr writes alone', async () => {
        const plugin = purrVite({ out: 'src/game' });
        const root = resolve(process.cwd(), 'web', 'tests', 'runners');
        plugin.configResolved({
            root,
            command: 'serve',
            logger: { info() {}, warn() {}, error() {} },
        });
        const clientCode = plugin.load('\0/@purrnet/vite/failures.js');
        assert.equal(typeof clientCode, 'string');
        assert.ok(clientCode.includes('purr:failure'));
        assert.ok(clientCode.includes('purr:reload'));
        assert.ok(clientCode.includes('Simulation.hotReload'));

        const env = { command: 'serve', mode: 'development' };
        const [ignored] = plugin.config({ root }, env).server.watch.ignored;
        assert.ok(ignored(resolve(root, 'src', 'game', 'game.js')));
        assert.ok(!ignored(resolve(root, 'src', 'player.ts')));
        const unwatched = plugin.config({ root, server: { watch: null } }, env).server;
        assert.ok(!('watch' in unwatched), 'a project that turned the watcher off keeps it off');
        assert.ok(unwatched.fs.deny.includes('.purrnet-web-game-*.json'), 'the file with a published game\'s token is not served');
    });

    console.log(`\n${passed} hot-reload tests passed`);
} finally {
    restoreWindow();
}
