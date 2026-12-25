// Repeatable `C11_frame_perf` benchmark for `@purrnet/cheetah` + `@purrnet/three`.
// Measures packet size and frame time at scale (5,000 entities, 16 components, moving and resting) with
// `purr_page_view_want` filtering off vs on, and verifies identical Three.js transforms plus immediate
// `purr_page_view_again` on first on-demand read.
//
//   node web/tests/bench.mjs [--entities 5000] [--frames 120] [--warmup 20] [--trace-frames]
import assert from 'node:assert/strict';
import { performance, PerformanceObserver } from 'node:perf_hooks';
import { Mesh, Scene } from 'three';
import { ensureMockWindow, MockEmbed, TRANSFORM_TYPE } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();

const { Simulation: ThreeSimulation } = await import(
    new URL('../packages/three/dist/index.js', import.meta.url).href
);
const { FramePacket } = await import(
    new URL('../packages/cheetah/dist/binding.js', import.meta.url).href
);

const args = process.argv.slice(2);
const numOpt = (name, fallback) => {
    const i = args.indexOf(name);
    if (i < 0 || i + 1 >= args.length) return fallback;
    const v = Number(args[i + 1]);
    return Number.isFinite(v) && v > 0 ? Math.floor(v) : fallback;
};

const ENTITY_COUNT = numOpt('--entities', 5000);
const FRAMES = numOpt('--frames', 120);
const WARMUP = numOpt('--warmup', 20);

// 16 components: Transform (40B) + Unit (16B, shown via sim.models) + 14 simulation-only components (504B/entity).
const SIM_COMPONENTS = [
    { name: 'Velocity',   size: 16 },
    { name: 'Combat',     size: 32 },
    { name: 'AiState',    size: 48 },
    { name: 'Pathing',    size: 64 },
    { name: 'Inventory',  size: 48 },
    { name: 'Buffs',      size: 32 },
    { name: 'Stats',      size: 40 },
    { name: 'Sensors',    size: 32 },
    { name: 'Cooldowns',  size: 24 },
    { name: 'Faction',    size: 16 },
    { name: 'Equipment',  size: 48 },
    { name: 'Navigation', size: 40 },
    { name: 'Targeting',  size: 32 },
    { name: 'Telemetry',  size: 32 },
];

const game = {
    name: 'c11-frame-perf',
    typesHash: 'hash-c11-bench',
    runtime: 'purr.js',
    program: { url: 'bench.wasm', sha256: '00' },
};

const schema = {
    typesHash: game.typesHash,
    types: [
        TRANSFORM_TYPE, // 0
        {
            name: 'Unit',
            kind: 'component',
            size: 16,
            fields: [
                { name: 'id', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                { name: 'speed', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
                { name: 'team', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 8, size: 4, element: 0 },
                { name: 'flags', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 12, size: 4, element: 0 },
            ],
        }, // 1
        ...SIM_COMPONENTS.map(({ name, size }) => ({
            name,
            kind: 'component',
            size,
            fields: [
                { name: 'value', type: 'int', kind: 'int', dim: 1, ref: -1, offset: 0, size: 4, element: 0 },
                { name: 'weight', type: 'float', kind: 'float', dim: 1, ref: -1, offset: 4, size: 4, element: 0 },
            ],
        })),
    ],
    enums: [],
};

const Unit = { kind: 'component', name: 'Unit', game };
const Combat = { kind: 'component', name: 'Combat', game };

function stats(samples) {
    const sorted = samples.slice().sort((a, b) => a - b);
    const sum = sorted.reduce((a, b) => a + b, 0);
    const at = (p) => sorted[Math.ceil(sorted.length * p) - 1];
    return {
        mean: sum / sorted.length,
        median: at(0.5),
        p95: at(0.95),
        p99: at(0.99),
        min: sorted[0],
    };
}

function round(n, digits = 3) {
    const f = 10 ** digits;
    return Math.round(n * f) / f;
}

// Pre-allocated simulation state so the benchmark measures packet writing, parsing and Three.js sync (not JS setup).
const posX = new Float32Array(ENTITY_COUNT);
const posY = new Float32Array(ENTITY_COUNT);
const posZ = new Float32Array(ENTITY_COUNT);
const velX = new Float32Array(ENTITY_COUNT);
for (let i = 0; i < ENTITY_COUNT; i++) {
    posX[i] = (i % 100) * 1.5;
    posY[i] = 0;
    posZ[i] = Math.floor(i / 100) * 1.5;
    velX[i] = 0.05 + (i % 7) * 0.01;
}

let moving = true;
let step = 0;

// Pre-allocated dense component payload buffers for realistic memcpy/blend write cost in MockEmbed
const extraPayloads = SIM_COMPONENTS.map(({ size }, cIdx) => {
    const buf = new Uint8Array(ENTITY_COUNT * size);
    const dv = new DataView(buf.buffer);
    for (let i = 0; i < ENTITY_COUNT; i++) {
        dv.setInt32(i * size, (cIdx + 1) * 1000 + i, true);
        dv.setFloat32(i * size + 4, (i % 32) * 0.25, true);
    }
    return buf;
});

function createBenchEmbed() {
    return new MockEmbed({
        schema,
        memoryPages: 256, // 16 MiB initial WASM memory (avoids resize noise during measurement)
        writeScene: (w) => {
            if (!w.again && moving) {
                step++;
                for (let i = 0; i < ENTITY_COUNT; i++) posX[i] += velX[i];
            }
            w.writeEntities(ENTITY_COUNT);
            // 0: Transform (40 bytes/entity)
            w.writeDenseComponent(0, 40, ENTITY_COUNT, (view, values, count, stride) => {
                for (let i = 0; i < count; i++) {
                    const at = values + i * stride;
                    view.setFloat32(at, posX[i], true);
                    view.setFloat32(at + 4, posY[i], true);
                    view.setFloat32(at + 8, posZ[i], true);
                    view.setFloat32(at + 12, 0, true);
                    view.setFloat32(at + 16, 0, true);
                    view.setFloat32(at + 20, 0, true);
                    view.setFloat32(at + 24, 1, true);
                    view.setFloat32(at + 28, 1, true);
                    view.setFloat32(at + 32, 1, true);
                    view.setFloat32(at + 36, 1, true);
                }
            });
            // 1: Unit (16 bytes/entity)
            w.writeDenseComponent(1, 16, ENTITY_COUNT, (view, values, count, stride) => {
                for (let i = 0; i < count; i++) {
                    const at = values + i * stride;
                    view.setInt32(at, i + 1, true);
                    view.setFloat32(at + 4, velX[i], true);
                    view.setInt32(at + 8, i & 1, true);
                    view.setInt32(at + 12, step, true);
                }
            });
            // 2..15: 14 simulation-only components (skipped completely when view_want is on!)
            for (let c = 0; c < SIM_COMPONENTS.length; c++) {
                const { size } = SIM_COMPONENTS[c];
                const src = extraPayloads[c];
                w.writeDenseComponent(2 + c, size, ENTITY_COUNT, (view, values) => {
                    new Uint8Array(view.buffer, view.byteOffset + values, src.byteLength).set(src);
                });
            }
        },
    });
}

function measureScenario(embed, sim, isMoving) {
    moving = isMoving;
    for (let i = 0; i < WARMUP; i++) sim.frame();
    const frameTimes = [];
    let packetBytes = 0;
    for (let i = 0; i < FRAMES; i++) {
        const t0 = performance.now();
        sim.frame();
        frameTimes.push(performance.now() - t0);
        packetBytes = embed.lastPacketSize;
    }
    // Also isolate pure FramePacket.parse() time on the already-written packet buffer
    const { host } = embed.page();
    const parser = new FramePacket();
    for (let i = 0; i < 10; i++) parser.parse(host.view());
    const parseTimes = [];
    for (let i = 0; i < FRAMES; i++) {
        const t0 = performance.now();
        parser.parse(host.view());
        parseTimes.push(performance.now() - t0);
    }
    return {
        packetBytes,
        sections: embed.lastSectionsWritten.length,
        frame: stats(frameTimes),
        parse: stats(parseTimes),
    };
}

// The models placed, and what follows the frame's handlers: those gone taken out, and the views
function showPacket(sim) {
    sim.placeFrame(sim.packet);
    sim.show(sim.packet);
}

// Reuse a parsed packet to separate Three.js work from the mock writer, input and parsing.
// The handwritten lower bound knows that all rows are dense and already in scene order.
// It still goes through Three.js setters, including the quaternion's Euler callback.
function densePlacement(sim, scene) {
    const packet = sim.packet;
    const { values, stride, count } = packet.sections.get(0);
    const v = packet.view;
    assert.equal(count, ENTITY_COUNT);
    assert.equal(stride, 40);
    const meshes = scene.children;
    return function direct() {
        for (let i = 0, at = values; i < count; ++i, at += stride) {
            const o = meshes[i];
            o.position.set(v.getFloat32(at, true), v.getFloat32(at + 4, true), v.getFloat32(at + 8, true));
            o.quaternion.set(v.getFloat32(at + 12, true), v.getFloat32(at + 16, true), v.getFloat32(at + 20, true),
                             v.getFloat32(at + 24, true));
            o.scale.set(v.getFloat32(at + 28, true), v.getFloat32(at + 32, true), v.getFloat32(at + 36, true));
        }
    };
}

function measurePresentation(sim, scene) {
    const direct = densePlacement(sim, scene);
    const packet = sim.packet;
    const meshes = scene.children;
    const count = ENTITY_COUNT;
    function check() {
        for (let i = 0; i < count; ++i) {
            const o = meshes[i];
            assert.equal(o.position.x, posX[i]);
            assert.equal(o.position.y, posY[i]);
            assert.equal(o.position.z, posZ[i]);
            assert.equal(o.quaternion.x, 0);
            assert.equal(o.quaternion.y, 0);
            assert.equal(o.quaternion.z, 0);
            assert.equal(o.quaternion.w, 1);
            assert.equal(o.scale.x, 1);
            assert.equal(o.scale.y, 1);
            assert.equal(o.scale.z, 1);
        }
    }
    check();
    const shown = [], handwritten = [];
    function measure(fn, samples, i) {
        const start = performance.now();
        fn();
        const elapsed = performance.now() - start;
        if (i >= 0) samples.push(elapsed);
    }
    const show = () => showPacket(sim);
    for (let i = -WARMUP; i < FRAMES; ++i) {
        if (i % 2 === 0) measure(direct, handwritten, i);
        measure(show, shown, i);
        if (i % 2 !== 0) measure(direct, handwritten, i);
    }
    check();
    const transform = { kind: 'component', name: 'Transform', game };
    const positions = new Float32Array(count * 3);
    const expected = new Float32Array(count * 3);
    const { values, stride } = packet.sections.get(0);
    const v = packet.view;
    const pack = () => sim.findAll(transform).copyTo(positions, 'localPosition');
    const byHand = () => {
        for (let i = 0, at = values; i < count; ++i, at += stride) {
            expected[3 * i] = v.getFloat32(at, true);
            expected[3 * i + 1] = v.getFloat32(at + 4, true);
            expected[3 * i + 2] = v.getFloat32(at + 8, true);
        }
    };
    const packed = [], manual = [];
    for (let i = -WARMUP; i < FRAMES; ++i) {
        if (i % 2 === 0) measure(byHand, manual, i);
        measure(pack, packed, i);
        if (i % 2 !== 0) measure(byHand, manual, i);
    }
    assert.equal(pack(), count);
    assert.deepEqual(positions, expected);
    console.log(`  ${count} positions, median us: copyTo ${(stats(packed).median * 1000).toFixed(1)}, handwritten ${(stats(manual).median * 1000).toFixed(1)}`);
    return { show: stats(shown), direct: stats(handwritten) };
}

// Opt-in paired runs of an earlier Three.js binding built in this checkout.
// Alternate first place each frame. Both see the same inputs and the same Three.js version.
async function compareBindings() {
    const { Simulation: Before } = await import('./.out/three-before.mjs');
    const sims = [Before, ThreeSimulation].map(Class => {
        const sim = Class.create(game, createBenchEmbed().page(), schema, { scene: new Scene() });
        sim.models(Unit, () => new Mesh());
        sim.setViewWant(true);
        return sim;
    });
    try {
        const prior = new Float32Array(ENTITY_COUNT);
        for (const phase of ['moving', 'resting', 'show', 'reorder']) {
            moving = phase === 'moving';
            const samples = [[], []];
            for (let i = -WARMUP; i < FRAMES; ++i) {
                if (moving) prior.set(posX);
                const tick = step;
                for (let n = 0; n < 2; ++n) {
                    const j = (i + n) & 1;
                    const sim = sims[j];
                    if (moving && n) {
                        posX.set(prior);
                        step = tick;
                    }
                    // Reverse just the model component's row order on every pass.
                    // All transform values still belong to their original entities.
                    if (phase === 'reorder') {
                        const { rows, count } = sim.packet.sections.get(1);
                        for (let row = 0; row < count; ++row)
                            sim.packet.view.setUint32(rows + row * 4, i % 2 ? count - row - 1 : row, true);
                    }
                    const start = performance.now();
                    if (phase === 'show' || phase === 'reorder') showPacket(sim);
                    else sim.frame();
                    const elapsed = performance.now() - start;
                    if (i >= 0) samples[j].push(elapsed);
                }
            }
            for (const sim of sims) {
                assert.equal(sim.scene.children.length, ENTITY_COUNT);
                for (let i = 0; i < ENTITY_COUNT; ++i)
                    assert.equal(sim.scene.children[i].position.x, posX[i]);
            }
            console.log(JSON.stringify({ phase, before: stats(samples[0]), after: stats(samples[1]) }));
        }
    } finally {
        for (const sim of sims) sim.close();
    }
}

// Opt in to memory probes: these can perturb timings, so keep the regular C11 run separate.
// Node delivers GC entries asynchronously. Compare their actual intervals with the timed calls.
async function traceFrames(sim) {
    for (const phase of ['moving', 'resting', 'show', 'direct']) {
        moving = phase === 'moving';
        const run = phase === 'direct' ? densePlacement(sim, sim.scene)
            : phase === 'show' ? () => showPacket(sim) : () => sim.frame();
        for (let i = 0; i < WARMUP; ++i) run();
        const collections = [];
        const observer = new PerformanceObserver(list => collections.push(...list.getEntries()));
        const starts = new Float64Array(FRAMES), ends = new Float64Array(FRAMES);
        const heap = new Float64Array(FRAMES), buffers = new Float64Array(FRAMES);
        observer.observe({ entryTypes: ['gc'] });
        try {
            for (let i = 0; i < FRAMES; ++i) {
                const before = process.memoryUsage();
                starts[i] = performance.now();
                run();
                ends[i] = performance.now();
                const after = process.memoryUsage();
                heap[i] = after.heapUsed - before.heapUsed;
                buffers[i] = after.arrayBuffers - before.arrayBuffers;
            }
            await new Promise(resolve => setImmediate(resolve));
            await new Promise(resolve => setImmediate(resolve));
            collections.push(...observer.takeRecords());
        } finally {
            observer.disconnect();
        }
        const times = ends.map((end, i) => end - starts[i]);
        const { median, p99 } = stats(times);
        const overlap = i => collections.some(gc => gc.startTime < ends[i] && gc.startTime + gc.duration > starts[i]);
        const quiet = Array.from(times.keys()).filter(i => !overlap(i));
        const tail = Array.from(times.keys()).filter(i => times[i] >= p99);
        console.log(JSON.stringify({ phase, frames: FRAMES, median: round(median), p99: round(p99),
            gcFrames: FRAMES - quiet.length, tailFrames: tail.length, tailWithGC: tail.filter(overlap).length,
            medianHeapDelta: quiet.length ? stats(quiet.map(i => heap[i])).median : null,
            medianBufferDelta: quiet.length ? stats(quiet.map(i => buffers[i])).median : null }));
    }
}

let pass = false;
let metrics = {};

try {
    if (args.includes('--compare-three')) await compareBindings();
    const embed = createBenchEmbed();
    const scene = new Scene();
    const sim = ThreeSimulation.create(game, embed.page(), schema, { scene });
    try {
        sim.models(Unit, () => new Mesh());
        // Establish initial scene (creates 5,000 THREE.Mesh objects once)
        sim.frame();
        assert.equal(scene.children.length, ENTITY_COUNT);

        // Pre-warm JIT on both paths before measuring so V8 tier-up doesn't skew either configuration
        sim.setViewWant(false);
        for (let i = 0; i < WARMUP; i++) sim.frame();
        sim.setViewWant(true);
        for (let i = 0; i < WARMUP; i++) sim.frame();

        if (args.includes('--trace-frames')) await traceFrames(sim);

        // 1. Baseline: view_want OFF (all 16 components carried every frame)
        sim.setViewWant(false);
        const movingOff = measureScenario(embed, sim, true);
        const restingOff = measureScenario(embed, sim, false);
        const samplePosOff = scene.children[0].position.x;
        const samplePosLastOff = scene.children[ENTITY_COUNT - 1].position.x;

        // 2. Filtered: view_want ON (only Transform + Unit carried every frame)
        sim.setViewWant(true);
        const restingOn = measureScenario(embed, sim, false);
        // Parity check on resting entities: exact same Three.js transforms!
        assert.equal(scene.children[0].position.x, samplePosOff);
        assert.equal(scene.children[ENTITY_COUNT - 1].position.x, samplePosLastOff);
        const movingOn = measureScenario(embed, sim, true);
        const presentation = measurePresentation(sim, scene);

        // Verify filtered packet excludes all 14 unrequested components
        assert.equal(movingOff.sections, 16);
        assert.equal(movingOn.sections, 2);
        assert.ok(movingOn.packetBytes < movingOff.packetBytes / 4,
            `expected >4x packet reduction (${movingOff.packetBytes} -> ${movingOn.packetBytes})`);

        // 3. On-demand first read check: sim.get(entity, Combat) triggers view_want + view_again once and returns exact live value
        const wantBefore = embed.wantCalls;
        const againBefore = embed.againCalls;
        const units = sim.entities(Unit);
        assert.equal(units.length, ENTITY_COUNT);
        const combat = sim.get(units[42], Combat);
        assert.equal(embed.wantCalls, wantBefore + 1);
        assert.equal(embed.againCalls, againBefore + 1);
        assert.deepEqual(combat, { value: 2042, weight: (42 % 32) * 0.25 });

        const packetReductionRatio = movingOff.packetBytes / movingOn.packetBytes;
        const packetSavedPct = (1 - movingOn.packetBytes / movingOff.packetBytes) * 100;
        const movingSpeedup = movingOff.frame.median / movingOn.frame.median;
        const restingSpeedup = restingOff.frame.median / restingOn.frame.median;

        metrics = {
            entities: ENTITY_COUNT,
            components: 2 + SIM_COMPONENTS.length,
            wantedComponents: 2,
            packetBytesOff: movingOff.packetBytes,
            packetBytesOn: movingOn.packetBytes,
            packetReductionRatio: round(packetReductionRatio, 2),
            packetSavedPct: round(packetSavedPct, 1),
            movingFrameMsOff: round(movingOff.frame.median, 3),
            movingFrameMsOn: round(movingOn.frame.median, 3),
            movingFrameP95MsOn: round(movingOn.frame.p95, 3),
            movingFrameP99MsOn: round(movingOn.frame.p99, 3),
            movingSpeedup: round(movingSpeedup, 2),
            restingFrameMsOff: round(restingOff.frame.median, 3),
            restingFrameMsOn: round(restingOn.frame.median, 3),
            restingFrameP95MsOn: round(restingOn.frame.p95, 3),
            restingFrameP99MsOn: round(restingOn.frame.p99, 3),
            restingSpeedup: round(restingSpeedup, 2),
            showMs: round(presentation.show.median),
            showP95Ms: round(presentation.show.p95),
            showP99Ms: round(presentation.show.p99),
            directMs: round(presentation.direct.median),
            parseMsOff: round(movingOff.parse.median, 3),
            parseMsOn: round(movingOn.parse.median, 3),
            parseP95MsOn: round(movingOn.parse.p95, 3),
            parseP99MsOn: round(movingOn.parse.p99, 3),
        };

        console.log(`C11_frame_perf (web, ${ENTITY_COUNT} entities, ${metrics.components} components, ${FRAMES} frames):`);
        console.log(`  packet bytes : ${metrics.packetBytesOff.toLocaleString()} B -> ${metrics.packetBytesOn.toLocaleString()} B (${metrics.packetReductionRatio}x smaller, -${metrics.packetSavedPct}%)`);
        console.log(`  moving frame : ${metrics.movingFrameMsOff} ms -> ${metrics.movingFrameMsOn} ms median (p95 ${metrics.movingFrameP95MsOn} ms, p99 ${metrics.movingFrameP99MsOn} ms, ${metrics.movingSpeedup}x faster)`);
        console.log(`  resting frame: ${metrics.restingFrameMsOff} ms -> ${metrics.restingFrameMsOn} ms median (p95 ${metrics.restingFrameP95MsOn} ms, p99 ${metrics.restingFrameP99MsOn} ms, ${metrics.restingSpeedup}x faster)`);
        console.log(`  packet parse : ${metrics.parseMsOff} ms -> ${metrics.parseMsOn} ms median`);
        console.log(`  parsed packet: show ${metrics.showMs} ms, direct dense placement ${metrics.directMs} ms median`);
        pass = true;
    } finally {
        sim.close();
    }
} finally {
    restoreWindow();
}

console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: 'C11_frame_perf', frontend: 'web', pass, metrics })}`);
if (!pass) process.exit(1);
