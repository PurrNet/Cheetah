// Real Vite lowering, WASM playback in Three.js, native server assets and clip-only edits.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { copyFileSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { build } from 'vite';
import { resolveBrowser } from './browser.mjs';
import purrPlugin, { buildDedicatedServer } from '../packages/vite/dist/index.js';
import { loadGlbRig, sampleGlbClip } from '../packages/vite/dist/lower/glb_anim.js';

const { values } = parseArgs({ options: { purr: { type: 'string' }, browser: { type: 'string' } } });
if (!values.purr) throw new Error('pass --purr <installed purr>');
process.env.PURR_COMMAND = resolve(values.purr);
const web = fileURLToPath(new URL('../', import.meta.url));
const root = join(web, 'tests', 'animator');
const out = join(web, 'tests', '.out', 'animator');
const dist = join(out, 'dist');
await build({ root, logLevel: 'error', build: { outDir: dist, emptyOutDir: true } });
const browser = resolveBrowser(values.browser);
if (!browser) throw new Error('pass --browser <Chrome or Edge>');
const result = spawnSync(process.execPath, [
    join(web, '..', 'cmake', 'run_web_served_test.mjs'), browser, join(dist, 'index.html'), join(out, 'browser'),
    '--routes', join(web, 'tests', 'dist-routes.mjs'), '--seconds', '45',
], { stdio: 'inherit', env: { ...process.env, PURR_TEST_DIST: dist } });
assert.equal(result.status, 0, 'Three.js pose playback');

const clip = 'clips/C_rig_0_Reach_0.clip';
const baked = readFileSync(join(root, 'node_modules/.purr/game', clip));
assert.equal(baked.toString('ascii', 0, 8), 'PURRCLIP');
assert.equal(baked.readUInt32LE(12), 2);
assert.equal(baked.readUInt32LE(16), 61);
for (let frame = 0; frame <= 60; ++frame) {
    const t = frame / 60;
    const expected = [2 + 4 * t, 0, 0, 0, 0, 0, 1, 1, 1, 1,
        0, 3, 0, 0, 0, Math.sin(Math.PI * t / 4), Math.cos(Math.PI * t / 4), 1, 1, 1 + t];
    expected.forEach((value, i) => assert.ok(Math.abs(baked.readFloatLE(24 + frame * 80 + i * 4) - value) < 1e-6,
        `frame ${frame} component ${i} expected ${value}`));
}
const dedicated = await buildDedicatedServer({ root, outDir: join(out, 'server'), title: 'animator' });
assert.deepEqual(readFileSync(join(dedicated.outDir, 'source', clip)), baked);

// The same rig as a GLB, then as external glTF. Change only the last position, preserving the byte count.
const edited = join(out, 'edited');
const src = join(edited, 'src');
mkdirSync(src, { recursive: true });
copyFileSync(join(root, 'tsconfig.json'), join(edited, 'tsconfig.json'));
copyFileSync(join(root, 'src/actor.ts'), join(src, 'actor.ts'));
const json = JSON.parse(readFileSync(join(root, 'src/reach.gltf'), 'utf8'));
const binary = Buffer.from(json.buffers[0].uri.split(',')[1], 'base64');
delete json.buffers[0].uri;
const body = JSON.stringify(json);
const padded = Buffer.from(body.padEnd(Math.ceil(body.length / 4) * 4));
const words = (...values) => {
    const bytes = Buffer.alloc(values.length * 4);
    values.forEach((value, i) => bytes.writeUInt32LE(value, i * 4));
    return bytes;
};
const glb = join(src, 'reach.glb');
writeFileSync(glb, Buffer.concat([words(0x46546c67, 2, 28 + padded.length + binary.length, padded.length, 0x4e4f534a),
    padded, words(binary.length, 0x004e4942), binary]));
const rig = loadGlbRig(glb);
assert.ok(!rig.error, rig.error);
assert.deepEqual(Buffer.from(sampleGlbClip(rig, 'Raise').bytes), baked);
json.buffers[0].uri = 'reach.bin';
const file = join(src, 'reach.bin');
writeFileSync(file, binary);
const gltf = join(src, 'reach.gltf');
writeFileSync(gltf, JSON.stringify(json));
const plugin = purrPlugin({ mode: 'distribution' });
plugin.configResolved({ root: edited, command: 'build', logger: console });
await plugin.buildStart();
const moduleText = () => readFileSync(join(src, 'game/game.js'), 'utf8');
const before = moduleText();
binary.writeFloatLE(9, 20);
writeFileSync(file, binary);
assert.deepEqual(await plugin.handleHotUpdate({ file, modules: ['unchanged'] }), []);
assert.notEqual(moduleText(), before, 'a same-size edit must produce a new pack');
assert.deepEqual(await plugin.handleHotUpdate({ file, modules: ['unchanged'] }), ['unchanged'],
    'a second notification for identical clip bytes must reuse the new pack');
assert.equal(readFileSync(join(edited, 'node_modules/.purr/game', clip)).readFloatLE(24 + 60 * 80), 9);
json.bufferViews[1].byteLength -= 4;
writeFileSync(gltf, JSON.stringify(json));
assert.match(loadGlbRig(gltf).error, /translation keys/);
delete json.skins;
json.nodes[1].children = [0];
writeFileSync(gltf, JSON.stringify(json));
assert.match(loadGlbRig(gltf).error, /cyclic bone hierarchy/);
console.log('passed: GLB, glTF, native server, 61 reference poses, same-size edits and malformed tracks');
