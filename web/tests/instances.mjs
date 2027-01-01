// `sim.instances` (@purrnet/three): every entity of a kind drawn with one InstancedMesh. Each instance is held to where a
// model of its own stands (`sim.models`, over a match that comes, goes, moves and changes parents at random), and what is
// written, shown, culled and refused is checked, against a match in memory.
//
//   node web/tests/instances.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { BoxGeometry, Color, Frustum, InstancedMesh, Matrix4, Mesh, MeshBasicMaterial, Object3D, PerspectiveCamera, Raycaster, Scene, Vector3 } from 'three';
import { ensureMockWindow, MockEmbed } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
MockEmbed.stamps = true; // As the program writes its packets
const { defineEntity, Physics3D, Simulated } = await import('@purrnet/cheetah');
const { bindEntity, bindSimulated } = await import('@purrnet/cheetah/binding');
const { Simulation } = await import('@purrnet/three');
const { at, crate, match, matchOf, near, passes, QUARTER, refusal, test, wander } = await import('./binding_match.mjs');

const geometry = new BoxGeometry(1, 1, 1), material = new MeshBasicMaterial();
const mesh = () => new Mesh(geometry, material);

const crowd = (name, kinds) => {
    const scene = new Scene(), made = matchOf(name, kinds);
    return { ...made, scene, sim: Simulation.create(made.game, made.page, made.schema, { scene }) };
};
/** Instance `i`'s matrix. */
const placeOf = (instances, i) => [...instances.instanceMatrix.array.subarray(i * 16, i * 16 + 16)];
const positionOf = (instances, i) => placeOf(instances, i).slice(12, 15);
/** The range the next draw uploads, by instances, and the draw's clearing of it. */
function drawn(instances) {
    const { instanceMatrix } = instances, { updateRanges } = instanceMatrix;
    assert.ok(updateRanges.length <= 1);
    const range = updateRanges[0] && [updateRanges[0].start / 16, (updateRanges[0].start + updateRanges[0].count) / 16];
    instanceMatrix.clearUpdateRanges();
    return range;
}

try {
    await test('every instance is where a model of its own would be, as a match comes, goes, moves and changes parents', () => {
        const changed = wander(7);
        const one = crowd('random-instances'), other = crowd('random-models');
        const instances = one.sim.instances(one.component('Crate'), geometry, material);
        assert.ok(instances instanceof InstancedMesh);
        other.sim.models(other.component('Crate'), mesh);
        const all = one.state.all;
        other.state.all = all;
        try {
            let most = 0;
            for (let frame = 0; frame < 400; frame++) {
                changed(all, frame);
                one.sim.frame();
                other.sim.frame();
                other.scene.updateMatrixWorld(true);
                const crates = one.sim.entities(one.component('Crate')), models = other.sim.entities(other.component('Crate'));
                assert.equal(instances.count, crates.length);
                assert.ok(instances.instanceMatrix.count >= instances.count);
                most = Math.max(most, instances.count);
                const point = new Vector3();
                models.forEach((entity, i) => {
                    const model = other.sim.modelOf(entity);
                    placeOf(instances, i).forEach((x, k) => {
                        const want = model.matrixWorld.elements[k];
                        assert.ok(Math.abs(x - want) <= 1e-4 * Math.max(1, Math.abs(want)), `frame ${frame}, instance ${i}, ${k}: ${x} for ${want}`);
                    });
                    // Within what it's culled by, to its corners
                    for (const corner of [-0.5, 0.5]) {
                        point.set(corner, 0.5, -corner).applyMatrix4(model.matrixWorld);
                        assert.ok(point.distanceTo(instances.boundingSphere.center) <= instances.boundingSphere.radius + 1e-3);
                    }
                });
            }
            assert.ok(most > 64, `it was filled past its first room (${most})`);
        } finally {
            one.sim.close();
            other.sim.close();
        }
        assert.equal(instances.parent, null, 'the match closed, and it left the scene');
    });

    await test('only what the match moved is written, and said to the renderer until it drew', () => {
        const { sim, state, component } = crowd('written');
        state.all = Array.from({ length: 10 }, (_, i) => crate(at(i)));
        const instances = sim.instances(component('Crate'), geometry, material);
        try {
            sim.frame();
            assert.deepEqual(drawn(instances), [0, 10]);
            const { version } = instances.instanceMatrix;
            sim.frame();
            assert.equal(instances.instanceMatrix.version, version, 'none moved');
            assert.equal(drawn(instances), undefined);
            state.all[3].place = at(3, 5);
            sim.frame();
            state.all[6].place = at(6, 5);
            sim.frame(); // Two frames, and one draw
            assert.deepEqual(drawn(instances), [3, 7]);
            near(positionOf(instances, 3), [3, 5, 0], 'the fourth');
            near(positionOf(instances, 6), [6, 5, 0], 'the seventh');
            state.all.pop();
            sim.frame();
            assert.deepEqual([instances.count, drawn(instances)], [9, undefined]);
            near(instances.boundingSphere.center.toArray(), [4, 2.5, 0], 'what they are culled by');
        } finally { sim.close(); }
    });

    await test('an instance is numbered as sim.entities lists it, for a color and a ray, past the room it began with', () => {
        const { sim, state, component } = crowd('numbered');
        state.all = Array.from({ length: 40 }, (_, i) => crate(at(i * 3)));
        const instances = sim.instances(component('Crate'), geometry, material);
        try {
            sim.frame();
            const red = new Color(1, 0, 0);
            instances.setColorAt(7, red);
            const ray = (x, y) => new Raycaster(new Vector3(x, y, 10), new Vector3(0, 0, -1)).intersectObject(instances);
            assert.deepEqual(ray(21, 0).map(hit => hit.instanceId).filter((id, i, all) => all.indexOf(id) === i), [7]);
            let freed = 0;
            instances.addEventListener('dispose', () => freed++);
            for (let i = 40; i < 200; i++) state.all.push(crate(at(i * 3)));
            sim.frame();
            assert.equal(freed, 1, 'the renderer lets go of the smaller buffers');
            assert.equal(instances.count, 200);
            const colorOf = i => { const color = new Color(); instances.getColorAt(i, color); return color.toArray(); };
            assert.deepEqual([colorOf(7), colorOf(150)], [[1, 0, 0], [1, 1, 1]]);
            assert.ok(instances.instanceColor.count >= 200);
            const entity = sim.entities(component('Crate'))[ray(450, 0)[0].instanceId];
            assert.equal(entity.localPosition.x, 450);
            const frustum = new Frustum(), camera = new PerspectiveCamera();
            const sees = () => frustum.setFromProjectionMatrix(new Matrix4().multiplyMatrices(camera.projectionMatrix, camera.matrixWorldInverse)).intersectsObject(instances);
            camera.position.set(450, 0, 20);
            camera.updateMatrixWorld();
            assert.equal(sees(), true);
            camera.position.set(0, 2000, 0);
            camera.updateMatrixWorld();
            assert.equal(sees(), false);
            state.all = [];
            sim.frame();
            assert.equal(instances.count, 0);
            assert.equal(ray(0, 0).length, 0);
        } finally { sim.close(); }
    });

    await test('of the calls an entity matches, the first one shows it', () => {
        for (const first of ['instances', 'models']) {
            const { sim, state, component, scene } = crowd(`first-${first}`);
            const both = crate(at(1), ['Crate', 'Barrel']), alone = crate(at(2), ['Crate']), barrel = crate(at(3), ['Barrel']);
            state.all = [both, alone, barrel];
            let instances;
            const calls = { instances: () => { instances = sim.instances(component('Crate'), geometry, material); }, models: () => sim.models(component('Barrel'), mesh) };
            try {
                for (const call of [first, ...Object.keys(calls).filter(call => call !== first)]) calls[call]();
                sim.frame();
                const [one, two] = sim.entities(component('Crate')), [, three] = sim.entities(component('Barrel'));
                const sized = i => placeOf(instances, i)[0] !== 0;
                assert.equal(instances.count, 2, 'each has its number, drawn or not');
                assert.deepEqual([sized(0), sized(1)], [first === 'instances', true]);
                assert.deepEqual([one, two, three].map(e => !!sim.modelOf(e)), [first === 'models', false, true]);
                near(instances.boundingSphere.center.toArray(), [first === 'instances' ? 1.5 : 2, 0, 0], 'the ones it draws');
                // One of the other kind becomes both
                const model = sim.modelOf(three);
                barrel.kinds = ['Crate', 'Barrel'];
                sim.frame();
                assert.deepEqual([instances.count, sized(2)], [3, first === 'instances']);
                assert.equal(sim.modelOf(three), first === 'models' ? model : undefined);
                assert.equal(model.parent, first === 'models' ? scene : null);
                // And neither again
                barrel.kinds = ['Barrel'];
                sim.frame();
                assert.ok(sim.modelOf(three));
                assert.equal(instances.count, 2);
            } finally { sim.close(); }
            assert.equal(scene.children.length, 0);
        }
    });

    await test('an instance under a parent, both at the start, is as wide as its geometry to a camera', () => {
        const { sim, state, component } = crowd('at-start');
        const parent = crate(at(0), []);
        state.all = [parent, crate(at(0), ['Crate'], parent)];
        const instances = sim.instances(component('Crate'), geometry, material);
        try {
            sim.frame(); // Its matrix is what Three.js had put there already
            assert.ok(Math.abs(instances.boundingSphere.radius - Math.sqrt(3) / 2) < 1e-6, `${instances.boundingSphere.radius}`);
        } finally {
            sim.close();
        }
    });

    await test("a model under an instance stands on it, also as what was a model becomes one", () => {
        const { sim, state, component, scene } = crowd('under');
        const under = crate([10, 0, 0, ...QUARTER, 2, 2, 2], ['Barrel']);
        const instances = sim.instances(component('Crate'), geometry, material);
        sim.models(component('Barrel'), mesh);
        try {
            state.all = [under, crate(at(1), ['Crate'], under)];
            sim.frame();
            near(positionOf(instances, 0), [10, 2, 0], 'an instance under a model');
            state.all = [under, crate(at(3), ['Barrel'], under)];
            sim.frame();
            const [, above] = sim.entities(component('Barrel')), model = sim.modelOf(above);
            const was = sim.modelOf(sim.entities(component('Barrel'))[0]);
            assert.equal(model.parent, was);
            under.kinds = ['Crate', 'Barrel']; // The one under it is an instance now
            sim.frame();
            assert.equal(was.parent, null, 'its model is gone');
            assert.equal(sim.modelOf(above), model);
            scene.updateMatrixWorld(true);
            near(model.getWorldPosition(new Vector3()).toArray(), [10, 6, 0], 'the rider');
            near(positionOf(instances, 0), [10, 0, 0], 'what it rides');
        } finally { sim.close(); }
    });

    await test("a physics body with no Transform is placed by the body, and the object itself stays the match's", () => {
        const { game, schema, component, page } = match('bodies');
        const scene = new Scene(), sim = Simulation.create(game, page, schema, { scene });
        const instances = sim.instances(component('Crate'), geometry, material);
        try {
            sim.frame();
            near(placeOf(instances, 0), [0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, -4, 5, 0, 1], 'a quarter turn at -4, 5');
            const elsewhere = new Object3D();
            elsewhere.add(instances);
            instances.position.set(1, 2, 3);
            instances.rotation.set(1, 0, 0);
            instances.scale.setScalar(2);
            sim.frame();
            assert.equal(instances.parent, scene);
            instances.updateMatrixWorld(true);
            assert.ok(instances.matrixWorld.equals(new Matrix4()));
        } finally { sim.close(); }
    });

    await test('@view methods run each frame with nothing, and one that takes the model is refused', async () => {
        const { sim, state, game, component } = crowd('views', ['Unit', 'Harvester', 'Tank']);
        const bound = { game, statics: null, fields: {}, staticFields: {}, commands: {}, heard: [], shown: [] };
        const seen = [];
        class Unit extends Simulated {
            tick() { seen.push([this, arguments.length]); }
            async wait() { seen.push('waits'); await null; }
        }
        class Harvester extends Unit { also() { seen.push('also'); } }
        class Tank extends Unit { aim(model) { seen.push(model); } }
        bindSimulated(Unit, { ...bound, name: 'Unit', component: component('Unit'), views: ['tick', 'wait'], waits: ['wait'] });
        bindSimulated(Harvester, { ...bound, name: 'Harvester', component: component('Harvester'), views: ['tick', 'wait', 'also'] });
        bindSimulated(Tank, { ...bound, name: 'Tank', component: component('Tank'), views: ['tick', 'aim'] });
        state.all = [crate(at(1), ['Unit']), crate(at(2), ['Unit', 'Harvester'])];
        try {
            refusal(() => sim.instances(Tank, geometry, material), 'Tank.aim is a @view that takes the model', 'sim.models(Tank, ...)');
            const instances = sim.instances(Unit, geometry, material);
            sim.frame();
            const [unit, harvester] = sim.entities(Unit);
            assert.ok(harvester instanceof Harvester);
            assert.deepEqual(seen, [[unit, 0], 'waits', [harvester, 0], 'waits', 'also']);
            await null;
            state.all.push(crate(at(3), ['Unit', 'Tank'])); // Found as the first Tank shows
            refusal(() => sim.frame(), 'instances(Unit, ...): Tank.aim is a @view that takes the model', 'sim.models(Unit, ...)');
            state.all.pop();
            sim.frame();
            assert.equal(instances.count, 2);
        } finally { sim.close(); }
    });

    await test('what instances have no use for, or cannot show, is refused with what to do', () => {
        const { sim, state, component } = crowd('refused');
        try {
            const one = component('Crate');
            refusal(() => sim.instances(one, () => geometry, material), 'instances(Crate, geometry, material) needs a Three.js BufferGeometry, not a function', 'not a function that makes it');
            refusal(() => sim.instances(one, mesh()), 'not a Mesh', 'mesh.geometry, mesh.material');
            refusal(() => sim.instances(one, undefined, material), 'not undefined', 'sim.instances(Crate, new BoxGeometry(), new MeshStandardMaterial())');
            refusal(() => sim.instances(one, geometry), 'needs a Three.js Material', 'not undefined');
            refusal(() => sim.instances(one, geometry, [material, 'red']), 'not "red"');
            refusal(() => sim.instances(one, geometry, []), 'needs a Three.js Material');
            refusal(() => sim.instances({ ...one, kind: 'singleton' }, geometry, material), 'instances needs a component');
            const instances = sim.instances(one, geometry, [material]);
            assert.deepEqual(instances.material, [material]);
            refusal(() => sim.instances(one, geometry, material), 'instances was called twice for Crate');
            refusal(() => sim.models(one, mesh), 'instances(Crate, ...) shows its entities already');
            sim.models(component('Barrel'), mesh);
            refusal(() => sim.instances(component('Barrel'), geometry, material), 'models(Barrel, ...) shows its entities already');
            state.all = [crate()];
            sim.frame();
            assert.equal(sim.modelOf(sim.entities(one)[0]), undefined);
        } finally { sim.close(); }

        const car = crowd('refused-car', ['Car', 'Animator.Animated']);
        const Car = defineEntity({ left: new Physics3D.WheelCollider({ mesh: 'WheelL' }) });
        bindEntity(Car, { name: 'Car', game: car.game, component: car.component('Car'), views: [],
            slots: [{ key: 'left', kind: 'component', componentName: 'Box3D.Wheel', part: 'Car_left' }] });
        try {
            refusal(() => car.sim.instances(Car, geometry, material), 'Car.left moves "WheelL"', 'sim.models(Car, ...)');
            car.sim.instances(car.component('Car'), geometry, material);
            car.state.all = [crate(at(0), ['Car', 'Animator.Animated'])];
            refusal(() => car.sim.frame(), 'an entity of Car has an animator', 'sim.models(Car, ...)');
        } finally { car.sim.close(); }
    });

    await test('a match that counts in pixels is refused before it starts', () =>
        assert.throws(() => Simulation.checkOwnOptions({ scene: new Scene() }, { pixels: 100 }),
            error => error.code === 'PWB0011' && /counts in pixels, which Three\.js can't show\. Remove `pixels`/.test(error.message)));

    await test('a build that numbers its types another way goes on with the same instances', () => {
        const { sim, state, component, schema, embed } = crowd('reloaded');
        state.all = [crate(at(1)), crate(at(2), ['Barrel']), crate(at(3))];
        const instances = sim.instances(component('Crate'), geometry, material);
        try {
            sim.frame();
            near(positionOf(instances, 1), [3, 0, 0], 'the second');
            const [transform, first, second] = schema.types;
            embed.setLayout({ ...schema, types: [second, first, { ...first, name: 'New' }, transform] }, 77n);
            state.all[2].place = at(4);
            sim.frame();
            assert.equal(instances.count, 2);
            near(positionOf(instances, 1), [4, 0, 0], 'the second, moved');
        } finally { sim.close(); }
    });
} finally {
    restoreWindow();
}
console.log(`instances: ${passes()} passed${process.exitCode ? ', some FAILED' : ''}`);
