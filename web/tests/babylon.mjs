// @purrnet/babylon against Babylon.js itself, in Node with its NullEngine: a match in memory (binding_match.mjs), where
// Three.js would put each model, and what a camera of each kind has an input ask.
//
//   node web/tests/babylon.mjs
import assert from 'node:assert/strict';
import { ensureMockWindow, MockEmbed, TRANSFORM_TYPE, list as listOf, sized, text } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
const { match, near, passes, riderClass, test } = await import('./binding_match.mjs');
const { ArcRotateCamera, Camera, FreeCamera, Mesh, NullEngine, Scene, TransformNode, Vector3 } = await import('@babylonjs/core');
const THREE = await import('three');
const { Simulation } = await import('@purrnet/babylon');
const { Simulation: ThreeSimulation } = await import('@purrnet/three');

const newScene = () => {
    const scene = new Scene(new NullEngine({ renderWidth: 1280, renderHeight: 720, textureSize: 512, deterministicLockstep: false, lockstepMaxSteps: 4 }));
    scene.useRightHandedSystem = true;
    return scene;
};
const drawn = model => model.computeWorldMatrix(true) && model.getAbsolutePosition().asArray();

try {
    await test('every model is where Three.js puts it, with turns about every axis', async () => {
        const turn = (x, y, z) => new THREE.Quaternion().setFromEuler(new THREE.Euler(x, y, z)).toArray();
        const poses = { rig: [10, 1, -4, ...turn(0.4, 1.1, -0.7), 2, 3, 0.5], rider: [3, -2, 5, ...turn(-1.2, 0.3, 2), 1, 1, 1] };
        const m = match('babylon', poses), seen = [], scene = newScene(), Rig = m.component('Rig'), Crate = m.component('Crate');
        const Rider = riderClass(m.game, m.component('Rider'), seen);
        const sim = Simulation.create(m.game, m.page, m.schema, { scene });
        sim.models(Rider, () => new Mesh('rider', scene));
        sim.models(Rig, () => new TransformNode('rig', scene));
        sim.models(Crate, () => new Mesh('crate', scene));
        sim.frame();
        const o = match('babylon-three', poses), world = new THREE.Scene();
        const three = ThreeSimulation.create(o.game, o.page, o.schema, { scene: world });
        three.models(o.component('Rider'), () => Object.assign(new THREE.Object3D(), { name: 'rider' }));
        three.models(o.component('Rig'), () => Object.assign(new THREE.Object3D(), { name: 'rig' }));
        three.models(o.component('Crate'), () => Object.assign(new THREE.Object3D(), { name: 'crate' }));
        const same = what => {
            sim.frame();
            three.frame();
            world.updateMatrixWorld(true);
            for (const name of ['rider', 'rig', 'crate']) {
                near([...scene.getNodeByName(name).computeWorldMatrix(true).m], world.getObjectByName(name).matrixWorld.elements, `${what}, the ${name}`);
            }
        };
        same('on the rig');
        const [model] = scene.getMeshesById('rider'), rig = scene.getNodeByName('rig');
        assert.equal(seen[0], model, "@view is called with the page's own model");
        assert.equal(model.parent, rig);
        // What stands isn't set again, since Babylon.js then works its matrix out again; what the page moved goes back
        let sets = 0;
        for (const of of [rig, model].flatMap(node => [node.position, node.rotationQuaternion, node.scaling])) {
            const { set } = Object.getPrototypeOf(of);
            of.set = (...to) => { sets++; return set.apply(of, to); };
        }
        same('standing');
        assert.equal(sets, 0);
        rig.position.y += 1;
        model.rotationQuaternion.z += 0.1;
        rig.scaling.x *= 2;
        same('moved, turned and scaled by the page');
        assert.equal(sets, 3);
        rig.rotationQuaternion = null;
        same('given Euler angles by the page');
        m.state.riding = o.state.riding = false;
        m.state.reversed = o.state.reversed = true;
        same('the rig on the rider');
        assert.equal(model.parent, null);
        assert.equal(rig.parent, model);
        m.state.riding = o.state.riding = true;
        m.state.reversed = o.state.reversed = false;
        same('and back again');
        for (const lost of [model, rig]) {
            const count = scene.meshes.length + scene.transformNodes.length;
            lost.dispose(); // And what's in it
            same('made again');
            assert.equal(scene.meshes.length + scene.transformNodes.length, count, 'as many as there were');
        }
        const crate = scene.getNodeByName('crate');
        m.state.crate = false;
        sim.frame();
        assert.ok(crate.isDisposed(), 'a model is disposed with its entity: Babylon.js would keep drawing it');
        sim.close();
        three.close();
        assert.equal(scene.meshes.length + scene.transformNodes.length, 0, 'close takes everything out');
    });

    await test('the active camera is the one an input asks, whatever depth it draws with', async () => {
        const m = match('babylon-camera'), scene = newScene(), sim = Simulation.create(m.game, m.page, m.schema, { scene });
        const agrees = (what, three) => {
            scene.render();
            sim.frame();
            three.updateProjectionMatrix();
            three.updateMatrixWorld(true);
            const want = new THREE.Matrix4().multiplyMatrices(three.matrixWorld, three.projectionMatrixInverse);
            for (const [x, y] of [[-1, -1], [1, 1], [0, 0], [0.5, -0.25]]) {
                // The line a click is on: what the match works out of the matrix, whatever its depths are
                const line = elements => {
                    const matrix = new THREE.Matrix4().fromArray(elements);
                    const a = new THREE.Vector3(x, y, -1).applyMatrix4(matrix), b = new THREE.Vector3(x, y, 0.9).applyMatrix4(matrix);
                    return [...a.toArray(), ...b.sub(a).normalize().toArray()];
                };
                near(line(sim.cameraToWorld), line(want.elements), `${what} at (${x}, ${y})`);
            }
            near(sim.cameraPlace, [...three.position.toArray(), ...three.getWorldDirection(new THREE.Vector3()).toArray()], `${what}, its place and the way it looks`);
        };
        const camera = new FreeCamera('free', new Vector3(3, 4, 12), scene);
        camera.setTarget(new Vector3(1, 0, -2));
        Object.assign(camera, { fov: 0.8, minZ: 0.5, maxZ: 200 });
        const like = new THREE.PerspectiveCamera(0.8 * 180 / Math.PI, 1280 / 720, 0.5, 200);
        like.position.set(3, 4, 12);
        like.lookAt(1, 0, -2);
        agrees('a perspective camera', like);
        scene.getEngine().useReverseDepthBuffer = true;
        camera.getProjectionMatrix(true);
        agrees('one of a reversed depth buffer', like);
        scene.getEngine().useReverseDepthBuffer = false;
        Object.assign(camera, { mode: Camera.ORTHOGRAPHIC_CAMERA, orthoLeft: -8, orthoRight: 8, orthoTop: 4.5, orthoBottom: -4.5 });
        const flat = new THREE.OrthographicCamera(-8, 8, 4.5, -4.5, 0.5, 200);
        flat.position.copy(like.position);
        flat.quaternion.copy(like.quaternion);
        agrees('an orthographic camera', flat);
        const orbit = scene.activeCamera = new ArcRotateCamera('orbit', 0.5, 1, 9, new Vector3(0, 1, 0), scene);
        orbit.maxZ = 0; // Without end
        scene.render();
        const seen = new THREE.PerspectiveCamera(orbit.fov * 180 / Math.PI, 1280 / 720, orbit.minZ, 100000);
        seen.position.fromArray(orbit.globalPosition.asArray());
        seen.lookAt(0, 1, 0);
        agrees('an orbiting camera', seen);
        sim.close();
    });

    await test("the match's animator poses the joints of a loaded character, and not its rider's", async () => {
        const game = { name: 'babylon-bones', typesHash: 'babylon-bones', runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
        const list = (name, element, offset) => ({ name, type: 'List', kind: 'list', dim: 1, ref: -1, offset, size: 4, element, is: listOf(name === 'pose' ? sized('Bone', 40) : text) });
        const schema = { typesHash: game.typesHash, enums: [], types: [TRANSFORM_TYPE,
            { name: 'Animator.Animated', kind: 'component', size: 0, fields: [], local: 2 },
            { name: 'Animator.Animated.local', kind: 'component', size: 8, fields: [list('pose', 40, 0), list('boneNames', 8, 4)] }] };
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(2, row => (row === 1 ? { parent: 0 } : null));
            w.writeComponent(0, 40, [0, 1], (v, at) => [0, 0, 0, 0, 0, 0, 1, 1, 1, 1].forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
            w.writeComponent(1, 0, [0, 1], () => {});
            const lists = [0, 1].map(row => [new Float32Array([row + 5, 0, 0, 0, 0, 0, 1, 1, 1, 1]), new Uint32Array([w.internString('Hips'), 0])]
                .map(list => w.internBytes(new Uint8Array(list.buffer))));
            w.writeComponent(2, 8, [0, 1], (v, at, row) => lists[row].forEach((n, i) => v.setUint32(at + i * 4, n, true)), { local: true });
        } });
        const scene = newScene(), sim = Simulation.create(game, embed.page(), schema, { scene }), hips = [];
        sim.models({ kind: 'component', name: 'Animator.Animated', game }, () => {
            const root = new TransformNode('__root__', scene), armature = new TransformNode('Armature', scene), bone = new TransformNode('Hips', scene);
            armature.parent = root;
            bone.parent = armature;
            hips.push(bone);
            return root;
        });
        sim.frame();
        assert.deepEqual(hips.map(bone => bone.position.x), [5, 6]);
        sim.close();
    });

    await test('the match ends with its scene, and refusals say what to give', async () => {
        const m = match('babylon-end'), scene = newScene(), sim = Simulation.create(m.game, m.page, m.schema, { scene });
        sim.models(m.component('Crate'), () => ({}));
        assert.throws(() => sim.frame(), error => error.code === 'PWB0011' && /must return a Babylon.js TransformNode/.test(error.message));
        scene.dispose();
        sim.frame(); // The page's render loop may still call it
        assert.throws(() => sim.entities(m.component('Crate')), /close/);
        assert.throws(() => Simulation.checkOwnOptions({}), error => error.code === 'PWB0011' && /needs a scene/.test(error.message));
        assert.throws(() => Simulation.checkOwnOptions({}, { pixels: 100 }), error => error.code === 'PWB0011' && /counts in pixels, which Babylon\.js can't show\. Remove `pixels`/.test(error.message));
        const left = newScene();
        left.useRightHandedSystem = false;
        assert.throws(() => Simulation.checkOwnOptions({ scene: left }), error => error.code === 'PWB0011' && /scene\.useRightHandedSystem = true/.test(error.message));
    });
} finally {
    restoreWindow();
    if (!process.exitCode) console.log(`babylon: ${passes()} passed`);
}
