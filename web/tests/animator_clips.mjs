// A GLB's animation as the samples purr bakes: evenly spaced from its start to its end, whatever its length, so a clip that
// isn't whole frames long still reaches its last pose (the match plays them at (frames - 1) / length a second). And what
// the lowering writes for purr beside its game.purr, as the project changes.
//
//   node web/tests/animator_clips.mjs [--purr <an installed purr>]        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadGlbRig, sampleGlbClip } from '../packages/vite/dist/lower/glb_anim.js';
import { Frontend, writeAssets } from '../packages/vite/dist/lower/index.js';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const purr = args.includes('--purr') ? resolve(args[args.indexOf('--purr') + 1]) : null;
const project = join(web, 'tests', '.out', 'animator-clips');
rmSync(project, { recursive: true, force: true });
mkdirSync(join(project, 'src'), { recursive: true });

// A bone that moves 1 along x a second, for `length` seconds
function animation(length) {
    const bytes = Buffer.alloc(8 + 24);
    bytes.writeFloatLE(length, 4);
    bytes.writeFloatLE(length, 8 + 12);
    return JSON.stringify({
        asset: { version: '2.0' }, scene: 0, scenes: [{ nodes: [0] }], nodes: [{ name: 'Root' }], skins: [{ joints: [0] }],
        buffers: [{ byteLength: bytes.length, uri: `data:application/octet-stream;base64,${bytes.toString('base64')}` }],
        bufferViews: [{ buffer: 0, byteOffset: 0, byteLength: 8 }, { buffer: 0, byteOffset: 8, byteLength: 24 }],
        accessors: [{ bufferView: 0, componentType: 5126, count: 2, type: 'SCALAR', min: [0], max: [length] },
                    { bufferView: 1, componentType: 5126, count: 2, type: 'VEC3' }],
        animations: [{ name: 'Slide', samplers: [{ input: 0, output: 1, interpolation: 'LINEAR' }],
                       channels: [{ sampler: 0, target: { node: 0, path: 'translation' } }] }],
    });
}
const slide = join(project, 'src', 'slide.gltf');
const sampled = (length, asked) => {
    writeFileSync(slide, animation(length));
    const rig = loadGlbRig(slide);
    assert.ok(!rig.error, rig.error);
    const clip = sampleGlbClip(rig, 'Slide', 60, asked);
    const view = Buffer.from(clip.bytes);
    // Where the match reads at a time (packages/animator, animator_bridge.c): between the frames of (frames - 1) / length
    const at = time => {
        const frame = Math.min(Math.max(time * ((clip.frames - 1) / clip.length), 0), clip.frames - 1);
        const low = Math.min(Math.floor(frame), clip.frames - 2), x = f => view.readFloatLE(24 + f * 40);
        return x(low) + (x(low + 1) - x(low)) * (frame - low);
    };
    return { ...clip, at };
};
const near = (a, b, what) => assert.ok(Math.abs(a - b) < 1e-5, `${what}: ${a} isn't ${b}`);
for (const length of [1, 0.77, 1.01, 0.01, 2.5]) {
    const clip = sampled(length);
    near(clip.length, length, 'its length');
    assert.equal(clip.rate, undefined, 'the rate is purr\'s to say, of the frames and the length');
    for (const part of [0, 0.25, 0.5, 1]) near(clip.at(length * part), length * part, `${length}s at ${part} of it`);
}
const cut = sampled(1, 0.77);
near(cut.length, 0.77, 'a duration shorter than the animation');
near(cut.at(0.77), 0.77, 'plays as much of it as it says');
const held = sampled(0.5, 2);
near(held.at(0.25), 0.25, 'a longer one plays it at its own speed');
near(held.at(1.75), 0.5, '...and stays in its last pose');
console.log('ok: a clip reaches its last pose at its end, whatever its length');

// ---- Root motion: how the first bone goes along the ground and turns about up is the object's, and the rest stays its pose
// The bone goes from [1, 2, 3] to [3, 2.5, 3] and turns a quarter about up in a second, under a node that lifts it by 1,
// turns it a quarter and halves it
{
    const quarter = Math.SQRT1_2;
    const values = [0, 1, 1, 2, 3, 3, 2.5, 3, 0, 0, 0, 1, 0, quarter, 0, quarter];
    const bytes = Buffer.alloc(values.length * 4);
    values.forEach((v, i) => bytes.writeFloatLE(v, i * 4));
    const file = join(project, 'src', 'walk.gltf');
    const view = (byteOffset, byteLength) => ({ buffer: 0, byteOffset, byteLength });
    writeFileSync(file, JSON.stringify({
        asset: { version: '2.0' }, scenes: [{ nodes: [1] }], skins: [{ joints: [0] }],
        nodes: [{ name: 'Hips' }, { name: 'Armature', children: [0], translation: [0, 1, 0], rotation: [0, quarter, 0, quarter], scale: [0.5, 0.5, 0.5] }],
        buffers: [{ byteLength: bytes.length, uri: `data:application/octet-stream;base64,${bytes.toString('base64')}` }],
        bufferViews: [view(0, 8), view(8, 24), view(32, 32)],
        accessors: [{ bufferView: 0, componentType: 5126, count: 2, type: 'SCALAR', min: [0], max: [1] },
                    { bufferView: 1, componentType: 5126, count: 2, type: 'VEC3' }, { bufferView: 2, componentType: 5126, count: 2, type: 'VEC4' }],
        animations: [{ name: 'Walk', samplers: [{ input: 0, output: 1 }, { input: 0, output: 2 }],
                       channels: [{ sampler: 0, target: { node: 0, path: 'translation' } }, { sampler: 1, target: { node: 0, path: 'rotation' } }] }],
    }));
    const rig = loadGlbRig(file);
    assert.ok(!rig.error, rig.error);
    const still = sampleGlbClip(rig, 'Walk'), clip = sampleGlbClip(rig, 'Walk', 60, undefined, true);
    assert.deepEqual([still.rooted, clip.rooted], [false, true], 'it\'s taken out where a PurrAnimator applies it');
    const float = at => Buffer.from(clip.bytes).readFloatLE(24 + at * 4), last = clip.frames - 1;
    const pose = frame => Array.from({ length: 7 }, (_, i) => float(frame * 10 + i));
    const gone = frame => Array.from({ length: 7 }, (_, i) => float(clip.frames * 10 + frame * 7 + i));
    const same = (a, b, what) => a.forEach((v, i) => near(v, b[i], `${what}, ${i}`));
    same(gone(0), [0, 0, 0, 0, 0, 0, 1], 'an object that hasn\'t gone');
    // In the model the bone is at [1.5, 2, -0.5], then [1.5, 2.25, -1.5]: over an object that turned a quarter about itself,
    // the first is at [-0.5, 2, -1.5], so the object went by [2, 0, 0]
    same(gone(last), [2, 0, 0, 0, quarter, 0, quarter], 'how far the object went');
    same(pose(0), [1, 2, 3, 0, 0, 0, 1], 'the bone at first');
    same(pose(last), [1, 2.5, 3, 0, 0, 0, 1], 'the bone over the object at last: it only rose');
    console.log('ok: a first bone that walks is root motion');
}

// ---- What's written for purr
const actor = (more = '', rig = 'clips: "./slide.gltf",') => `import { AnimatorController, defineEntity, PurrAnimator, simulate, Simulated } from "@purrnet/cheetah";
${more}
export const Rig = AnimatorController.define({ ${rig} params: { lean: "float" },
    layers: [{ name: "Base", states: { Slide: { ${rig ? '' : 'duration: 1'} } } }] });
export class Actor extends Simulated {
    @simulate move(anim: PurrAnimator) { anim.setFloat("lean", 1); }
}
export const Model = defineEntity({ actor: Actor, anim: new PurrAnimator({ controller: Rig }) });
`;
writeFileSync(join(project, 'tsconfig.json'), JSON.stringify({ compilerOptions: { target: 'ES2022', module: 'ESNext', moduleResolution: 'bundler',
    lib: ['ES2022', 'DOM'], types: [], skipLibCheck: true }, include: ['src'] }));
writeFileSync(slide, animation(0.77));
const game = join(project, 'game');
const lower = text => {
    writeFileSync(join(project, 'src', 'actor.ts'), text);
    const lowered = new Frontend(project).lower({ title: 'clips' });
    assert.deepEqual(lowered.problems, []);
    return writeAssets(game, lowered);
};
const map = () => readFileSync(join(game, 'animators.purrbake.map'), 'utf8');
assert.equal(lower(actor()), true, 'the first is new');
const clip = 'C_Rig_0_Slide_0.clip', first = map();
assert.deepEqual(readdirSync(join(game, 'clips')), [clip]);
assert.equal(lower(actor()), false, 'the same again is the same game');
assert.equal(lower(actor('\n// A line above moves the places alone')), false, 'a line above a controller isn\'t another game');
assert.notEqual(map(), first, '...and its messages are at its new place');
if (purr) {
    const baked = spawnSync(purr, ['bake', join(game, 'animators.purrbake')], { encoding: 'utf8' });
    assert.equal(baked.status, 0, baked.stderr);
    const rate = Number(/rate = ([\d.]+)/.exec(baked.stdout)?.[1]);
    near(rate, 47 / 0.77, 'the rate purr plays 48 frames of 0.77s at');
    console.log("ok: purr's rate has the last frame at the clip's end");
}
assert.equal(lower(actor('', '')), true, 'a controller with no rig');
assert.deepEqual(readdirSync(join(game, 'clips')), [], 'a clip nothing plays goes');
writeFileSync(join(project, 'src', 'actor.ts'), 'import { Simulated } from "@purrnet/cheetah";\nexport class Actor extends Simulated {}\n');
assert.equal(writeAssets(game, new Frontend(project).lower({ title: 'clips' })), true, 'no controller left');
assert.ok(!existsSync(join(game, 'animators.purrbake')) && !existsSync(join(game, 'animators.purrbake.map')));
console.log('ok: what purr bakes follows the project');
