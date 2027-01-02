// @purrnet/pixi3d against PixiJS 3D itself, in Node with nothing drawn: a match in memory (binding_match.mjs), where
// Three.js would put each model, the joints of a loaded character, and what a camera has an input ask wherever its view is
// on the canvas.
//
//   node web/tests/pixi3d.mjs
import assert from 'node:assert/strict';
import { ensureMockWindow, MockEmbed, TRANSFORM_TYPE, list as listOf, sized, text } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
const { match, near, passes, riderClass, test } = await import('./binding_match.mjs');
const { Camera3D, Container3D, Matrix4, Model3D, Scene3DSource, View3D } = await import('@pixi/3d');
const { Container } = await import('pixi.js');
const THREE = await import('three');
const { Simulation } = await import('@purrnet/pixi3d');
const { Simulation: ThreeSimulation } = await import('@purrnet/three');

const named = label => new Container3D({ label });
const all = root => root.children.flatMap(child => [child, ...all(child)]);
const find = (view, label) => all(view.root).find(node => node.label === label);
const worldOf = node => [...node.getGlobalTransform().elements];

try {
    await test('every model is where Three.js puts it, with turns about every axis', async () => {
        const turn = (x, y, z) => new THREE.Quaternion().setFromEuler(new THREE.Euler(x, y, z)).toArray();
        const poses = { rig: [10, 1, -4, ...turn(0.4, 1.1, -0.7), 2, 3, 0.5], rider: [3, -2, 5, ...turn(-1.2, 0.3, 2), 1, 1, 1] };
        const m = match('pixi3d', poses), seen = [], view = new View3D({ width: 1280, height: 720 });
        const Rig = m.component('Rig'), Crate = m.component('Crate'), Rider = riderClass(m.game, m.component('Rider'), seen);
        const sim = Simulation.create(m.game, m.page, m.schema, { view });
        sim.models(Rider, () => named('rider'));
        sim.models(Rig, () => named('rig'));
        sim.models(Crate, () => named('crate'));
        sim.frame();
        const o = match('pixi3d-three', poses), world = new THREE.Scene();
        const three = ThreeSimulation.create(o.game, o.page, o.schema, { scene: world });
        for (const name of ['Rider', 'Rig', 'Crate']) three.models(o.component(name), () => Object.assign(new THREE.Object3D(), { name: name.toLowerCase() }));
        const same = what => {
            sim.frame();
            three.frame();
            world.updateMatrixWorld(true);
            for (const name of ['rider', 'rig', 'crate']) near(worldOf(find(view, name)), world.getObjectByName(name).matrixWorld.elements, `${what}, the ${name}`);
        };
        same('on the rig');
        const model = find(view, 'rider'), rig = find(view, 'rig');
        assert.equal(seen[0], model, "@view is called with the page's own model");
        assert.equal(model.parent, rig);
        // What stands isn't set again, since PixiJS 3D then works its matrix out again; what the page moved goes back
        let sets = 0;
        for (const of of [rig, model].flatMap(node => [node.position, node.quaternion, node.scale])) {
            const { set } = of;
            of.set = (...to) => { sets++; return set.apply(of, to); };
        }
        same('standing');
        assert.equal(sets, 0);
        rig.position.y += 1;
        model.quaternion.z += 0.1;
        rig.scale.x *= 2;
        same('moved, turned and scaled by the page');
        assert.equal(sets, 3);
        rig.rotation.set(0.1, 0.2, 0.3);
        same('given Euler angles by the page');
        m.state.riding = o.state.riding = false;
        m.state.reversed = o.state.reversed = true;
        same('the rig on the rider');
        assert.equal(rig.parent, model);
        m.state.riding = o.state.riding = true;
        m.state.reversed = o.state.reversed = false;
        same('and back again');
        for (const lost of [model, rig]) {
            const count = all(view.root).length;
            lost.destroy({ children: true });
            same('made again');
            assert.equal(all(view.root).length, count, 'as many as there were');
        }
        const crate = find(view, 'crate');
        m.state.crate = false;
        sim.frame();
        assert.ok(crate.destroyed, 'a model is destroyed with its entity: its geometry and material would keep it');
        sim.close();
        three.close();
        assert.deepEqual(all(view.root), [view.camera], 'close takes everything out');
    });

    await test("the view's camera is the one an input asks, wherever on the canvas the view is", async () => {
        const m = match('pixi3d-camera'), camera = new Camera3D(), view = new View3D({ camera, width: 1280, height: 720 });
        const [w, h] = [window.innerWidth, window.innerHeight], stage = new Container();
        stage.addChild(view);
        const sim = Simulation.create(m.game, m.page, m.schema, { view });
        camera.position.set(3, 4, 12);
        camera.lookAt({ x: 1, y: 0, z: -2 });
        const place = new THREE.Vector3(3, 4, 12), look = new THREE.Vector3(-2, -4, -14).normalize();
        // The line a click at a pixel of the canvas is on, by the match and by the view's own camera
        const agrees = what => {
            sim.frame();
            for (const [px, py] of [[0.5, 0.5], [0.1, 0.2], [0.9, 0.7]]) {
                const local = [px * view.width, py * view.height], on = view.toGlobal({ x: local[0] - view.anchor.x * view.width, y: local[1] - view.anchor.y * view.height });
                const own = new THREE.PerspectiveCamera(camera.fov, view.width / view.height, camera.near, camera.far);
                own.position.copy(place);
                own.lookAt(1, 0, -2);
                own.updateMatrixWorld(true);
                const want = new THREE.Vector3(px * 2 - 1, 1 - py * 2, 0.5).unproject(own).sub(place).normalize();
                const matrix = new THREE.Matrix4().fromArray(sim.cameraToWorld), x = on.x / w * 2 - 1, y = 1 - on.y / h * 2;
                const a = new THREE.Vector3(x, y, -1).applyMatrix4(matrix), b = new THREE.Vector3(x, y, 0.9).applyMatrix4(matrix);
                near(b.sub(a).normalize().toArray(), want.toArray(), `${what} at (${px}, ${py})`);
            }
            near(sim.cameraPlace, [...place.toArray(), ...look.toArray()], `${what}, its place and the way it looks`);
        };
        view.width = w;
        view.height = h;
        agrees('a view that fills the canvas');
        view.width = 300;
        view.height = 200;
        view.position.set(40, 90);
        agrees('a view in a corner');
        view.anchor.set(0.5);
        view.scale.set(0.5, 0.75);
        stage.position.set(70, 10);
        agrees('a view that is scaled, by its middle, in a stage that is moved');
        sim.close();
    });

    await test("the match's animator poses the nodes and the joints of a loaded character, and not its rider's", async () => {
        const game = { name: 'pixi3d-bones', typesHash: 'pixi3d-bones', runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
        const list = (name, element, offset) => ({ name, type: 'List', kind: 'list', dim: 1, ref: -1, offset, size: 4, element, is: listOf(name === 'pose' ? sized('Bone', 40) : text) });
        const schema = { typesHash: game.typesHash, enums: [], types: [TRANSFORM_TYPE,
            { name: 'Animator.Animated', kind: 'component', size: 0, fields: [], local: 2 },
            { name: 'Animator.Animated.local', kind: 'component', size: 8, fields: [list('pose', 40, 0), list('boneNames', 8, 4)] }] };
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(2, row => (row === 1 ? { parent: 0 } : null));
            w.writeComponent(0, 40, [0, 1], (v, at) => [0, 0, 0, 0, 0, 0, 1, 1, 1, 1].forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
            w.writeComponent(1, 0, [0, 1], () => {});
            const lists = [0, 1].map(row => [new Float32Array([row + 5, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, row + 7, 0, 0, 0, 0, 1, 1, 1, 1]),
                new Uint32Array([w.internString('Hips'), 0, w.internString('Hat'), 0])].map(list => w.internBytes(new Uint8Array(list.buffer))));
            w.writeComponent(2, 8, [0, 1], (v, at, row) => lists[row].forEach((n, i) => v.setUint32(at + i * 4, n, true)), { local: true });
        } });
        const view = new View3D({ width: 1280, height: 720 }), sim = Simulation.create(game, embed.page(), schema, { view }), made = [];
        sim.models({ kind: 'component', name: 'Animator.Animated', game }, () => {
            // What Model3D.from has of a file: a joint is numbers in the skeleton, but for one with a mesh under it, which is a node
            const model = new Model3D(new Scene3DSource({
                nodes: [{ label: 'Hips', isJoint: true, children: [1, 2] }, { label: 'Spine', isJoint: true, position: [0, 1, 0] }, { label: 'Hat' }],
                scenes: [{ children: [0] }],
                skins: [{ skeletonParent: [-1, 0, 0], skeletonJoints: [0, 1, 2], skeletonNodes: [0, 1, 2], skeletonLabels: ['Hips', 'Spine', 'Hat'],
                    inverseBindMatrices: new Float32Array([0, 1, 2].flatMap(() => new Matrix4().toArray())), parentNode: -1 }] }));
            const [skeleton] = model.skeletons, hat = all(model).find(node => node.label === 'Hat');
            made.push({ model, hat, skeleton });
            return model;
        });
        sim.frame();
        for (const { skeleton } of made) skeleton.updateWorld();
        assert.deepEqual(made.map(({ hat }) => hat.position.y), [7, 8]);
        assert.deepEqual(made.map(({ skeleton }) => skeleton.localPosition[0]), [5, 6]);
        assert.deepEqual(made.map(({ skeleton }) => [...skeleton.localPosition.slice(3, 6)]), [[0, 1, 0], [0, 1, 0]], "a joint the match doesn't pose stays as it was");
        assert.deepEqual(made.map(({ skeleton }) => skeleton.localPosition[7]), [7, 8], 'a node its skeleton follows takes the joint with it');
        assert.equal(made[1].model.parent, made[0].model);
        sim.close();
    });

    await test('the match ends with its view, and refusals say what to give', async () => {
        const m = match('pixi3d-end'), view = new View3D({ width: 1280, height: 720 }), sim = Simulation.create(m.game, m.page, m.schema, { view });
        sim.models(m.component('Crate'), () => new Container());
        assert.throws(() => sim.frame(), error => error.code === 'PWB0011' && /must return a PixiJS 3D Container3D/.test(error.message));
        view.destroy();
        sim.frame(); // The page's ticker may still call it
        assert.throws(() => sim.entities(m.component('Crate')), /close/);
        assert.throws(() => Simulation.checkOwnOptions({}), error => error.code === 'PWB0011' && /needs a view/.test(error.message));
        assert.throws(() => Simulation.checkOwnOptions({}, { pixels: 100 }), error => error.code === 'PWB0011' && /counts in pixels, which PixiJS 3D can't show\. Remove `pixels`/.test(error.message));
        assert.throws(() => Simulation.checkOwnOptions({ view: { root: 1, camera: 2 } }), error => /another copy of @pixi\/3d/.test(error.message));
    });
} finally {
    restoreWindow();
    if (!process.exitCode) console.log(`pixi3d: ${passes()} passed`);
}
