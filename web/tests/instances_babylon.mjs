// `sim.instances` of @purrnet/babylon: every entity of a kind drawn with one mesh, by Babylon.js's thin instances, in Node
// with its NullEngine. Each instance is held to where a model of its own stands (`sim.models`, over a match that comes, goes,
// moves and changes parents at random), and what the GPU's buffers would hold to what the match has. What every renderer
// shares of it is instances.mjs's to check, and what a canvas shows instances_draw_babylon.js's.
//
//   node web/tests/instances_babylon.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { ensureMockWindow, MockEmbed } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
MockEmbed.stamps = true; // As the program writes its packets
const { FreeCamera, Mesh, MeshBuilder, MultiMaterial, NullEngine, Ray, Scene, StandardMaterial, TransformNode, Vector3 } = await import('@babylonjs/core');
const { Simulation } = await import('@purrnet/babylon');
const { at, crate, match, matchOf, near, passes, refusal, test, wander } = await import('./binding_match.mjs');

const newScene = () => {
    const engine = new NullEngine({ renderWidth: 1280, renderHeight: 720, textureSize: 512, deterministicLockstep: false, lockstepMaxSteps: 4 });
    // What each buffer that may change would hold on a GPU, which takes nothing past a buffer's end
    const { createDynamicVertexBuffer, updateDynamicVertexBuffer } = engine;
    engine.createDynamicVertexBuffer = function (data, ...rest) {
        const buffer = createDynamicVertexBuffer.call(this, data, ...rest);
        buffer.holds = typeof data === 'number' ? new Float32Array(data / 4) : Float32Array.from(data);
        return buffer;
    };
    engine.updateDynamicVertexBuffer = function (buffer, data, offset = 0, bytes = undefined) {
        const given = bytes === undefined ? data : data.subarray(0, bytes / 4);
        assert.ok(offset / 4 + given.length <= buffer.holds.length, 'no more is sent than there is room for');
        buffer.holds.set(given, offset / 4);
        engine.sent.push([offset / 64, (offset / 4 + given.length) / 16]);
        return updateDynamicVertexBuffer.call(this, buffer, data, offset, bytes);
    };
    engine.sent = [];
    const scene = new Scene(engine);
    scene.useRightHandedSystem = true;
    new FreeCamera('camera', new Vector3(0, 0, 50), scene);
    return scene;
};
const crowd = (name, kinds) => {
    const scene = newScene(), made = matchOf(name, kinds);
    return { ...made, scene, sent: () => scene.getEngine().sent.splice(0), sim: Simulation.create(made.game, made.page, made.schema, { scene }) };
};
const box = (scene, name = 'crate') => MeshBuilder.CreateBox(name, {}, scene);
/** The instances' matrices, as the GPU would have them, which are those Babylon.js casts rays by. */
function matricesOf(mesh) {
    const { holds } = mesh.getVertexBuffer('world0').getBuffer(), { matrixData } = mesh._thinInstanceDataStorage, count = mesh.thinInstanceCount * 16;
    assert.ok(holds.length >= count);
    assert.deepEqual(holds.subarray(0, count), matrixData.subarray(0, count), 'what was sent');
    return holds;
}
const placeOf = (mesh, i) => [...matricesOf(mesh).subarray(i * 16, i * 16 + 16)];
const positionOf = (mesh, i) => placeOf(mesh, i).slice(12, 15);
const NOTHING = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1];
const down = (scene, x, y) => scene.pickWithRay(new Ray(new Vector3(x, y, 1000), new Vector3(0, 0, -1), 2000));

try {
    await test('every instance is where a model of its own would be, as a match comes, goes, moves and changes parents', () => {
        const changed = wander(11), one = crowd('babylon-instances'), other = crowd('babylon-models');
        const mesh = box(one.scene);
        assert.equal(one.sim.instances(one.component('Crate'), mesh), mesh);
        other.sim.models(other.component('Crate'), () => box(other.scene));
        const all = one.state.all;
        other.state.all = all;
        const corner = new Vector3();
        let most = 0, none = 0;
        for (let frame = 0; frame < 400; frame++) {
            changed(all, frame);
            if (frame % 100 === 99) all.length = 0; // And begins again
            one.sim.frame();
            other.sim.frame();
            one.scene.render();
            const crates = one.sim.entities(one.component('Crate')), models = other.sim.entities(other.component('Crate'));
            assert.equal(mesh.thinInstanceCount, crates.length || 1);
            most = Math.max(most, crates.length);
            if (!crates.length) {
                none++;
                assert.deepEqual(placeOf(mesh, 0), NOTHING);
            }
            const held = matricesOf(mesh), { boundingBox, boundingSphere } = mesh.getBoundingInfo();
            models.forEach((entity, i) => {
                const want = other.sim.modelOf(entity).computeWorldMatrix(true);
                want.m.forEach((x, k) => assert.ok(Math.abs(held[i * 16 + k] - x) <= 1e-4 * Math.max(1, Math.abs(x)), `frame ${frame}, instance ${i}, ${k}`));
                // Within what it's culled by, to its corners
                for (const side of [-0.5, 0.5]) {
                    Vector3.TransformCoordinatesFromFloatsToRef(side, 0.5, -side, want, corner);
                    assert.ok(Vector3.Distance(corner, boundingSphere.centerWorld) <= boundingSphere.radiusWorld + 1e-3);
                    for (const axis of ['x', 'y', 'z']) {
                        assert.ok(corner[axis] >= boundingBox.minimumWorld[axis] - 1e-3 && corner[axis] <= boundingBox.maximumWorld[axis] + 1e-3);
                    }
                }
            });
        }
        assert.ok(most > 64, `it was filled past its first room (${most})`);
        assert.ok(none > 3, `it was emptied (${none})`);
        one.sim.close();
        other.sim.close();
        assert.ok(mesh.isDisposed(), 'the match closed, and the mesh with it');
    });

    await test('only what the match moved is sent, and Babylon.js looks at none of the matrices for it', () => {
        const { sim, state, component, scene, sent } = crowd('babylon-sent');
        state.all = Array.from({ length: 10 }, (_, i) => crate(at(i)));
        const mesh = sim.instances(component('Crate'), box(scene));
        sent();
        sim.frame();
        assert.deepEqual(sent(), [[0, 1], [0, 10]], 'the first comes back, and then all of them');
        scene.render();
        let passed = 0;
        const { thinInstanceRefreshBoundingInfo } = mesh;
        mesh.thinInstanceRefreshBoundingInfo = function (...args) { passed++; return thinInstanceRefreshBoundingInfo.apply(this, args); };
        sim.frame();
        scene.render();
        assert.deepEqual(sent(), [], 'none moved');
        state.all[3].place = at(3, 5);
        state.all[6].place = at(6, 5);
        sim.frame();
        scene.render();
        assert.deepEqual(sent(), [[3, 7]]);
        near(positionOf(mesh, 3), [3, 5, 0], 'the fourth');
        near(mesh.thinInstanceGetWorldMatrices()[3].getTranslation().asArray(), [3, 5, 0], 'and as Babylon.js gives it');
        state.all[3].place = at(3, 6);
        sim.frame();
        near(mesh.thinInstanceGetWorldMatrices()[3].getTranslation().asArray(), [3, 6, 0], 'again');
        sent();
        state.all.pop();
        sim.frame();
        assert.deepEqual([mesh.thinInstanceCount, sent()], [9, []]);
        assert.equal(mesh.thinInstanceGetWorldMatrices().length, 9);
        near(mesh.getBoundingInfo().boundingSphere.centerWorld.asArray(), [4, 3, 0], 'what they are culled by');
        assert.equal(passed, 0);
        sim.close();
    });

    await test('an instance is numbered as sim.entities lists it, for a pick and what the page gives each, past the room it began with', () => {
        const { sim, state, component, scene } = crowd('babylon-numbered');
        const Crate = component('Crate'), mesh = sim.instances(Crate, box(scene));
        mesh.thinInstanceRegisterAttribute('color', 4); // Before there are any
        mesh.thinInstanceSetBuffer('glow', new Float32Array([3]), 1); // As long as what it draws, and not to change
        state.all = Array.from({ length: 40 }, (_, i) => crate(at(i * 3)));
        sim.frame();
        const own = kind => mesh._userThinInstanceBuffersStorage.data[kind];
        assert.ok(own('instanceColor').length >= 160 && own('glow').length >= 40);
        assert.deepEqual([...own('glow').subarray(0, 3)], [3, 0, 0]);
        assert.ok(mesh.thinInstanceSetAttributeAt('color', 7, [1, 0, 0, 1]));
        assert.equal(down(scene, 21, 0).thinInstanceIndex, 7);
        assert.equal(down(scene, 22.5, 0).hit, false, 'between two');
        for (let i = 40; i < 300; i++) state.all.push(crate(at(i * 3)));
        sim.frame();
        assert.equal(mesh.thinInstanceCount, 300);
        assert.ok(own('instanceColor').length >= 1200 && own('glow').length >= 300);
        assert.equal(mesh.getVertexBuffer('instanceColor').getBuffer().holds.length, own('instanceColor').length, 'on the GPU too');
        assert.deepEqual([...own('instanceColor').subarray(28, 32)], [1, 0, 0, 1]);
        assert.deepEqual([...own('instanceColor').subarray(1196, 1200)], [1, 1, 1, 1], "the mesh's own color");
        const picked = down(scene, 750, 0);
        assert.equal(sim.entities(Crate)[picked.thinInstanceIndex].localPosition.x, 750);
        near(picked.pickedPoint.asArray(), [750, 0, 0.5], 'where it was hit');
        const { activeCamera } = scene;
        const seen = (x, y) => {
            activeCamera.position.set(x, y, 20);
            activeCamera.setTarget(new Vector3(x, y, 0));
            scene.render();
            return scene.getActiveMeshes().data.slice(0, scene.getActiveMeshes().length).includes(mesh);
        };
        assert.deepEqual([seen(750, 0), seen(0, 2000)], [true, false]);
        state.all = [];
        sim.frame();
        assert.equal(down(scene, 0, 0).hit, false, 'with none, neither the first nor the mesh itself');
        assert.deepEqual(placeOf(mesh, 0), NOTHING);
        state.all = [crate(at(0)), crate(at(3))]; // Where those were that had been written there
        sim.frame();
        assert.equal(down(scene, 0, 0).thinInstanceIndex, 0);
        assert.equal(down(scene, 3, 0).thinInstanceIndex, 1);
        sim.close();
    });

    await test('none are drawn before there are any, and one another model shows is of no size', () => {
        const { sim, state, component, scene } = crowd('babylon-first');
        sim.models(component('Barrel'), () => box(scene, 'barrel'));
        const mesh = sim.instances(component('Crate'), box(scene));
        scene.render(); // Before the first frame
        assert.deepEqual([mesh.thinInstanceCount, placeOf(mesh, 0)], [1, NOTHING]);
        assert.equal(down(scene, 0, 0).hit, false);
        state.all = [crate(at(0), ['Crate', 'Barrel']), crate(at(3))];
        sim.frame();
        assert.equal(down(scene, 0, 0).pickedMesh.name, 'barrel');
        assert.equal(down(scene, 0, 0).thinInstanceIndex, -1);
        assert.equal(down(scene, 3, 0).thinInstanceIndex, 1);
        assert.equal(sim.modelOf(sim.entities(component('Crate'))[1]), undefined);
        sim.close();
    });

    await test("the mesh is the match's to place, is shown if it was hidden, and is wherever a body is", () => {
        const { game, schema, component, page } = match('babylon-instanced');
        const scene = newScene(), sim = Simulation.create(game, page, schema, { scene }), template = box(scene);
        template.isVisible = false; // As what others are copied from is
        template.setEnabled(false);
        const mesh = sim.instances(component('Crate'), template);
        assert.ok(mesh.isVisible && mesh.isEnabled());
        sim.frame();
        near(placeOf(mesh, 0), [0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, -4, 5, 0, 1], 'a quarter turn at -4, 5');
        for (const turned of [() => mesh.rotation.set(1, 0, 0), () => { mesh.rotationQuaternion = mesh.rotation.toQuaternion().set(1, 0, 0, 0); }]) {
            mesh.parent = new TransformNode('elsewhere', scene);
            mesh.position.set(1, 2, 3);
            turned();
            mesh.scaling.setAll(2);
            sim.frame();
            assert.equal(mesh.parent, null);
            assert.ok(mesh.computeWorldMatrix(true).isIdentity());
        }
        sim.close();
    });

    await test('meshes that shared a shape each have their own instances, and the copy that is left its own shape', () => {
        const { sim, state, component, scene } = crowd('babylon-shared');
        const first = box(scene), second = first.clone('barrel'), left = first.clone('left');
        assert.equal(first.geometry, second.geometry);
        sim.instances(component('Crate'), first);
        sim.instances(component('Barrel'), second);
        state.all = [crate(at(3)), crate(at(6)), crate(at(9), ['Barrel'])];
        sim.frame();
        scene.render();
        near(positionOf(first, 0), [3, 0, 0], 'a crate');
        near(positionOf(second, 0), [9, 0, 0], 'a barrel');
        assert.deepEqual([first.thinInstanceCount, second.thinInstanceCount, left.hasThinInstances], [2, 1, false]);
        assert.equal(left.isVerticesDataPresent('world0'), false);
        assert.equal(left.getTotalVertices(), 24);
        sim.close();
        assert.deepEqual([first.isDisposed(), second.isDisposed(), left.isDisposed()], [true, true, false]);
    });

    await test('a mesh of many materials is picked by instance, and its materials stay as the match closes', () => {
        const { sim, state, component, scene } = crowd('babylon-materials');
        const parts = ['wood', 'iron'].map((name, i) => {
            const part = box(scene, name);
            part.position.y = i;
            part.material = new StandardMaterial(name, scene);
            return part;
        });
        const mesh = sim.instances(component('Crate'), Mesh.MergeMeshes(parts, true, true, undefined, false, true));
        assert.ok(mesh.material instanceof MultiMaterial && mesh.subMeshes.length === 2);
        state.all = [crate(at(0)), crate(at(300))];
        sim.frame();
        scene.render();
        assert.deepEqual([0, 1].map(y => down(scene, 300, y).thinInstanceIndex), [1, 1]);
        assert.equal(down(scene, 300, 2).hit, false);
        const materials = [...mesh.material.subMaterials];
        sim.close();
        assert.ok(materials.every(material => scene.materials.includes(material)));
    });

    await test('what a motion blur compares the places with has room for them all', () => {
        const { sim, state, component, scene } = crowd('babylon-previous');
        const mesh = sim.instances(component('Crate'), box(scene)), effect = { onBindObservable: { hasObservers: () => false }, _bonesComputationForcedToCPU: false };
        scene.needsPreviousWorldMatrices = true;
        // What draws thin instances keeps the last places, on a GPU: the NullEngine draws none
        const draw = () => { mesh._bind = mesh._draw = () => {}; mesh._renderWithThinInstances(mesh.subMeshes[0], 0, effect, scene.getEngine()); };
        state.all = Array.from({ length: 10 }, (_, i) => crate(at(i)));
        sim.frame();
        draw();
        draw();
        assert.ok(mesh.isVerticesDataPresent('previousWorld0'));
        for (let i = 10; i < 200; i++) state.all.push(crate(at(i)));
        sim.frame();
        assert.equal(mesh.isVerticesDataPresent('previousWorld0'), false, 'made again as it draws');
        draw();
        draw(); // Would send past the end of one with room for the first
        assert.equal(mesh.getVertexBuffer('previousWorld3').getBuffer().holds[199 * 16 + 12], 199);
        sim.close();
    });

    await test('all of them are sent again to a GPU that a browser took away, also those not drawn then', async () => {
        const { sim, state, component, scene } = crowd('babylon-restored');
        const mesh = sim.instances(component('Crate'), box(scene)), engine = scene.getEngine();
        state.all = Array.from({ length: 10 }, (_, i) => crate(at(i)));
        sim.frame();
        state.all[4].place = at(4, 1);
        sim.frame();
        const gone = state.all.splice(5);
        sim.frame();
        mesh.geometry._rebuild(); // As Babylon.js does: with nothing of what was sent in parts
        engine.onContextRestoredObservable.notifyObservers(engine);
        near(positionOf(mesh, 4), [4, 1, 0], 'one that stands');
        state.all.push(...gone);
        sim.frame();
        for (let i = 5; i < 10; i++) near(positionOf(mesh, i), [i, 0, 0], 'one that came back');
        const { observers } = engine.onContextRestoredObservable, heard = observers.length;
        sim.close();
        engine.onContextRestoredObservable.notifyObservers(engine);
        await new Promise(done => setTimeout(done)); // Babylon.js takes one out once the page's own code has run
        assert.equal(observers.length, heard - 1);
    });

    await test('a mesh the page disposed stays so, and the match goes on', () => {
        const { sim, state, component, scene } = crowd('babylon-disposed');
        const mesh = sim.instances(component('Crate'), box(scene));
        state.all = [crate(at(1))];
        sim.frame();
        mesh.dispose();
        for (let i = 0; i < 100; i++) state.all.push(crate(at(i)));
        sim.frame();
        state.all = [];
        sim.frame();
        assert.equal(sim.entities(component('Crate')).length, 0);
        scene.render();
        sim.close();
    });

    await test('a match that closes with its scene leaves nothing heard', () => {
        const { sim, state, component, scene } = crowd('babylon-closed');
        const mesh = sim.instances(component('Crate'), box(scene)), { onContextRestoredObservable } = scene.getEngine();
        state.all = [crate(at(1))];
        sim.frame();
        scene.dispose();
        assert.ok(mesh.isDisposed());
        assert.equal(onContextRestoredObservable.hasObservers(), false);
        assert.throws(() => sim.entities(component('Crate')), /PWB0009/);
    });

    await test('what instances cannot be made of is refused with what to do, and the doing does it', () => {
        const { sim, state, component, scene } = crowd('babylon-refused', ['Crate', 'Barrel', 'Chest', 'Pot', 'Jar']);
        const one = component('Crate');
        refusal(() => sim.instances(one, () => box(scene)), 'instances(Crate, mesh) needs a Babylon.js Mesh, not a function', 'not a function that makes it');
        refusal(() => sim.instances(one), 'not undefined', 'sim.instances(Crate, MeshBuilder.CreateBox("Crate", {}, scene))');
        refusal(() => sim.instances(one, new StandardMaterial('red', scene)), 'not a StandardMaterial');

        const gone = box(scene, 'gone');
        gone.dispose();
        refusal(() => sim.instances(one, gone), '"gone", which is disposed', 'Make another');
        refusal(() => sim.instances(one, new Mesh('empty', scene)), '"empty", which has nothing to draw');

        const source = box(scene, 'source'), instance = source.createInstance('instance');
        refusal(() => sim.instances(one, instance), 'not an InstancedMesh', 'instance.sourceMesh.clone()');
        refusal(() => sim.instances(one, source), '"source", which other meshes are instances of', 'mesh.clone()');
        const turning = box(scene, 'turning');
        turning.billboardMode = Mesh.BILLBOARDMODE_ALL;
        refusal(() => sim.instances(one, turning), '"turning", whose billboardMode', 'sim.models(Crate, ...)');

        // As a file's root and its parts are
        const root = new TransformNode('root', scene), lid = box(scene, 'lid'), base = box(scene, 'base'), hinge = new Mesh('hinge', scene);
        base.parent = root;
        lid.parent = hinge;
        hinge.parent = base;
        lid.position.y = 1;
        /** `given`, once what its refusal says to do is done to it. */
        const merged = (kind, given, ...said) => {
            let recipe;
            refusal(() => {
                try { sim.instances(kind, given); } catch (error) {
                    [, recipe] = /(Mesh\.MergeMeshes\(.*\))\.$/.exec(error.message) ?? [];
                    throw error;
                }
            }, ...said);
            return new Function('Mesh', 'node', 'mesh', `return ${recipe.replace(' as Mesh[]', '')};`)(Mesh, given, given);
        };
        const whole = merged(one, base, '"base", which has other meshes in it', 'Make one mesh of them');
        assert.equal(whole.getTotalVertices(), 48);
        sim.instances(one, whole);
        const part = box(scene, 'part');
        part.parent = root;
        sim.instances(component('Barrel'), merged(component('Barrel'), root, 'not a TransformNode', 'Make one mesh of them'));

        refusal(() => sim.instances(component('Chest'), whole), 'which has thin instances already', 'mesh.clone()');
        sim.instances(component('Chest'), whole.clone('chest'));

        const placed = box(scene, 'placed'), above = new TransformNode('above', scene);
        above.scaling.setAll(3);
        placed.parent = above;
        placed.position.x = 2;
        refusal(() => sim.instances(component('Pot'), placed), '"placed", which has a position, rotation or scale of its own', 'where each Pot is',
            'mesh.setParent(null); mesh.bakeCurrentTransformIntoVertices();');
        placed.setParent(null);
        placed.bakeCurrentTransformIntoVertices();
        sim.instances(component('Pot'), placed);
        state.all = [crate(at(100), ['Pot'])];
        sim.frame();
        assert.deepEqual([107, 104].map(x => down(scene, x, 1.4).hit), [true, false], 'as large as it was, and beside its entity');

        refusal(() => sim.instances(one, box(scene)), 'instances was called twice for Crate');
        sim.models(component('Jar'), () => box(scene));
        refusal(() => sim.instances(component('Jar'), box(scene)), 'models(Jar, ...) shows its entities already');
        sim.close();
    });
} finally {
    restoreWindow();
}
console.log(`babylon instances: ${passes()} passed${process.exitCode ? ', some FAILED' : ''}`);
