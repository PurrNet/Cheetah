// node web/tests/bench_batches.mjs after building the web packages. Time the packet reader and
// Three.js together, excluding simulation, packet writing, the user's batch copy and GPU drawing.
import assert from 'node:assert/strict';
import { performance } from 'node:perf_hooks';
import { Mesh, Scene } from 'three';
import { ensureMockWindow, MockEmbed, TRANSFORM_TYPE } from './mock_embed.mjs';

const restore = ensureMockWindow();
const { Simulation } = await import('../packages/three/dist/index.js');
const game = { name: 'batches', typesHash: 'batch-test', runtime: 'purr.js', program: { url: 'bench.wasm', sha256: '00' } };
const Unit = { name: 'Unit', kind: 'component', game };
const transform = { name: 'Transform', kind: 'component', game };
const schema = { typesHash: game.typesHash, types: [TRANSFORM_TYPE, { name: 'Unit', kind: 'component', size: 4, fields: [] }], enums: [] };

function run(count, models, replace) {
    const scene = new Scene();
    const embed = new MockEmbed({ schema, writeScene(w) {
        w.writeEntities(count);
        w.writeDenseComponent(0, 40, count, (v, at, n, stride) => {
            for (let i = 0; i < n; ++i, at += stride) {
                v.setFloat32(at, i, true);
                for (let off = 24; off < 40; off += 4) v.setFloat32(at + off, 1, true);
            }
        });
        if (models) w.writeDenseComponent(1, 4, models, () => {});
    } });
    const sim = Simulation.create(game, embed.page(), schema, { scene });
    try {
        if (models) sim.models(Unit, () => new Mesh());
        sim.frame();
        const packet = sim.packet, view = packet.view;
        const positions = new Float32Array(count * 3);
        const samples = [];
        for (let frame = -120; frame < 240; ++frame) {
            view.setFloat32(packet.sections.get(0).values, frame, true);
            if (replace) view.setUint32(48 + (count - 1) * 32, count + frame + 121, true);
            const start = performance.now();
            const error = packet.parse(new Uint8Array(view.buffer, view.byteOffset, view.byteLength));
            sim.placeFrame(packet);
            sim.show(packet);
            const us = (performance.now() - start) * 1000;
            if (frame >= 0) samples.push(us);
            assert.equal(error, null);
            assert.equal(packet.fresh.length, replace ? 1 : 0);
            assert.equal(packet.gone.length, replace ? 1 : 0);
            assert.equal(scene.children.length, models);
            if (models) assert.equal(scene.children[0].position.x, frame);
        }
        assert.equal(sim.findAll(transform).copyTo(positions, 'localPosition'), count);
        assert.equal(positions[0], 239);
        assert.equal(positions[(count - 1) * 3], count - 1);
        samples.sort((a, b) => a - b);
        console.log(`${count} entities, ${models} models, ${replace ? 'one replaced' : 'stable'}: median ${samples[119].toFixed(1)} us, p95 ${samples[227].toFixed(1)} us`);
    } finally { sim.close(); }
}

try {
    for (const n of [1000, 10000, 50000]) run(n, 0, false);
    run(10000, 100, false);
    run(10000, 0, true);
    run(10000, 10000, false);
    run(10000, 10000, true); // What the lists of who came and went cost: this, less the one above
} finally { restore(); }
