// What a car's wheels move in its model (@purrnet/three's wheels.ts): the child a Physics3D.WheelCollider's `mesh` names
// is where the wheel is, against Box3D.WheelPose's sums done here in the world, whatever holds it in the model; a name
// the model lacks is said once; one that comes later is found; and a build with other types, reloaded, goes on.
//
//   node web/tests/wheel_meshes.mjs   (after `npm --prefix web run build`)
import assert from 'node:assert/strict';
import { Bone, Group, Matrix4, Mesh, Quaternion, Scene, Skeleton, SkinnedMesh, Vector3 } from 'three';
import { ensureMockWindow, MockEmbed, pageOver, TRANSFORM_TYPE, list as listOf, sized, text } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
const { defineEntity, Physics3D } = await import(new URL('../packages/cheetah/dist/index.js', import.meta.url).href);
const { bindEntity } = await import(new URL('../packages/cheetah/dist/binding.js', import.meta.url).href);
const { Simulation } = await import(new URL('../packages/three/dist/index.js', import.meta.url).href);

const number = (name, offset) => ({ name, type: 'float', kind: 'float', dim: 1, ref: -1, offset, size: 4, element: 0 });
const vector = (name, dim, offset) => ({ name, type: `float${dim}`, kind: 'float', dim, ref: -1, offset, size: dim * 4, element: 0 });
const BODY = { name: 'Box3D.Body', kind: 'component', size: 28, fields: [vector('position', 3, 0), vector('rotation', 4, 12)] };
const TURNED = { name: 'Box3D.Turned', kind: 'struct', size: 8, fields: [number('by', 0), number('angle', 4)] };
const wheelType = turned => ({
    name: 'Box3D.Wheel', kind: 'component', size: 52, fields: [
        vector('center', 3, 0), vector('rotation', 4, 12), number('suspensionDistance', 28), number('targetPosition', 32),
        number('steerAngle', 36), { name: 'turned', type: 'Box3D.Turned', kind: 'struct', dim: 1, ref: turned, offset: 40, size: 8, element: 0 },
        number('compression', 48),
    ],
});
const kept = name => ({ name, kind: 'component', size: 16, fields: [{ name: 'of', type: 'Entity<Box3D.Wheel>', kind: 'entity', dim: 1, ref: -1, offset: 0, size: 16, element: 0 }] });
const marker = name => ({ name, kind: 'component', size: 0, fields: [] });

const makeGame = typesHash => ({ name: 'cars', typesHash, runtime: 'purr.js', program: { url: 'cars.wasm', size: 1 }, pack: null, flags: [] });
const makeSchema = (game, types) => ({ typesHash: game.typesHash, enums: [], types });

/** The car's entities: 0 the car, then its wheels (`wheels`: each its kept component's name and its row's values). */
function carEmbed(schema, state) {
    const typeOf = name => schema.types.findIndex(type => type.name === name);
    return new MockEmbed({
        schema, writeScene: w => {
            const { wheels, cars = 1 } = state;
            const each = 1 + wheels.length;
            w.writeEntities(cars * each, null);
            const all = Array.from({ length: cars }, (_, i) => i * each);
            w.writeComponent(typeOf('Car'), 0, all, () => {});
            w.writeComponent(typeOf('Box3D.Body'), 28, all, (v, at) => [...state.position, ...state.turn].forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
            for (const [i, wheel] of wheels.entries()) {
                w.writeComponent(typeOf(wheel.kept), 16, all, (v, at, row) => {
                    v.setUint32(at, 1, true);
                    v.setUint32(at + 8, row + 1 + i + 1, true);
                });
            }
            w.writeComponent(typeOf('Box3D.Wheel'), 52, all.flatMap(car => wheels.map((_, i) => car + 1 + i)), (v, at, row) => {
                const wheel = wheels[(row % each) - 1];
                [...wheel.center, ...wheel.rotation, wheel.suspensionDistance, wheel.targetPosition, wheel.steerAngle, 0, wheel.angle, wheel.compression]
                    .forEach((n, i) => v.setFloat32(at + i * 4, n, true));
            });
        },
    });
}

/** Box3D.WheelPose, in the world: the place, and how much the wheel has turned what was still. */
function pose(state, wheel) {
    const turn = new Quaternion(...state.turn), rotation = new Quaternion(...wheel.rotation);
    const at = new Vector3(0, wheel.compression - wheel.suspensionDistance * (1 - wheel.targetPosition), 0).applyQuaternion(rotation)
        .add(new Vector3(...wheel.center)).applyQuaternion(turn).add(new Vector3(...state.position));
    const steered = new Quaternion().setFromAxisAngle(new Vector3(0, 1, 0), wheel.steerAngle * Math.PI / 180);
    const rolled = new Quaternion().setFromAxisAngle(new Vector3(1, 0, 0), wheel.angle);
    return { at, turned: turn.multiply(rotation).multiply(steered).multiply(rolled) };
}

/** The wheel's object is there, and turned by that over how it was on the car at rest (`rest`, its matrix on the model). */
function assertPosed(model, child, state, wheel, rest, what) {
    model.updateWorldMatrix(true, true);
    const { at, turned } = pose(state, wheel);
    const is = new Vector3().setFromMatrixPosition(child.matrixWorld);
    assert.ok(is.distanceTo(at) < 1e-5, `${what}: at ${is.toArray()}, and the wheel is at ${at.toArray()}`);
    const wants = new Matrix4().makeRotationFromQuaternion(turned).multiply(rest);
    for (const axis of [[1, 0, 0], [0, 1, 0], [0, 0, 1]]) {
        const has = new Vector3(...axis).transformDirection(child.matrixWorld);
        const want = new Vector3(...axis).transformDirection(wants);
        assert.ok(has.distanceTo(want) < 1e-5, `${what}: its ${axis} points ${has.toArray()}, not ${want.toArray()}`);
    }
}
const restOf = (model, child) => {
    model.updateWorldMatrix(true, true);
    return model.matrixWorld.clone().invert().multiply(child.matrixWorld);
};

const slant = new Quaternion().setFromAxisAngle(new Vector3(1, 2, 3).normalize(), 0.7).toArray();
const wheelRow = (keptBy, more = {}) => ({
    kept: keptBy, center: [-0.8, -0.1, 1.3], rotation: [0, 0, 0, 1], suspensionDistance: 0.25, targetPosition: 0.5, steerAngle: 25, angle: 2.2,
    compression: 0.04, ...more,
});

let passed = 0;
async function test(name, body) {
    const said = [], error = console.error;
    console.error = (...args) => said.push(args.join(' '));
    try {
        await body(said);
        passed++;
        console.log(`ok - ${name}`);
    } catch (problem) {
        console.log(`FAILED - ${name}\n${problem.stack ?? problem}`);
        process.exitCode = 1;
    } finally {
        console.error = error;
    }
}

function define(game, meshes) {
    const Car = defineEntity(Object.fromEntries(Object.entries(meshes).map(([key, mesh]) => [key, new Physics3D.WheelCollider({ mesh })])));
    const component = { kind: 'component', name: 'Car', game };
    bindEntity(Car, {
        name: 'Car', game, component, views: [],
        slots: Object.keys(meshes).map(key => ({ key, kind: 'component', componentName: 'Box3D.Wheel', part: `Car_${key}` })),
    });
    return { Car, component };
}
const load = (game, embed) => {
    const scene = new Scene();
    return { scene, sim: Simulation.create(game, embed.page(), embed.schema, { scene }) };
};

try {
    await test("a mesh rides, steers and rolls as its wheel, whatever holds it in the model", said => {
        const game = makeGame('hash-pose');
        const { Car } = define(game, { left: 'WheelL', right: 'WheelR', deep: 'Wheel Deep' });
        const schema = makeSchema(game, [TRANSFORM_TYPE, TURNED, wheelType(1), BODY, marker('Car'), kept('Car_left'), kept('Car_right'), kept('Car_deep')]);
        const state = {
            position: [3, 1, -2], turn: slant, wheels: [
                wheelRow('Car_left'),
                wheelRow('Car_right', { center: [0.8, -0.1, 1.3], steerAngle: -14, angle: -0.6, targetPosition: 0, compression: 0.2 }),
                wheelRow('Car_deep', { center: [0.8, 0, -1.3], rotation: new Quaternion().setFromAxisAngle(new Vector3(0, 0, 1), 0.2).toArray() }),
            ],
        };
        const embed = carEmbed(schema, state);
        const { sim } = load(game, embed);
        // One straight in the model, one turned about; one in a scaled, turned and mirrored holder, its name as GLTFLoader has it
        const model = new Group();
        model.scale.setScalar(2);
        const left = new Mesh(), right = new Mesh(), holder = new Group(), inner = new Group(), deep = new Mesh();
        left.name = 'WheelL';
        right.name = 'WheelR';
        right.quaternion.setFromAxisAngle(new Vector3(0, 1, 0), Math.PI);
        right.scale.set(1.2, 1.2, 1.2);
        deep.name = 'Wheel_Deep';
        deep.quaternion.setFromAxisAngle(new Vector3(0, 0, 1), 0.4);
        holder.position.set(0.3, 0.2, -0.4);
        holder.quaternion.setFromAxisAngle(new Vector3(0, 1, 1).normalize(), 0.9);
        holder.scale.set(-0.5, 0.5, 0.5);
        inner.position.set(0, 1, 0);
        inner.quaternion.setFromAxisAngle(new Vector3(1, 0, 0), -1.1);
        inner.scale.setScalar(3);
        model.add(left, right, holder.add(inner.add(deep)));
        const rests = [left, right, deep].map(child => restOf(model, child));
        sim.models(Car, () => model);
        sim.frame();
        assert.equal(embed.againCalls, 0, 'the first frame has all the wheels are placed by');
        const check = when => [left, right, deep].forEach((child, i) => assertPosed(model, child, state, state.wheels[i], rests[i], `${child.name}, ${when}`));
        check('the first frame');
        state.position = [5, 2, 0];
        state.wheels[0].angle = 40;
        state.wheels[2].compression = 0.25;
        state.wheels[2].steerAngle = 90;
        sim.frame();
        check('the next');
        assert.deepEqual(right.scale.toArray(), [1.2, 1.2, 1.2]);
        assert.deepEqual(said, []);
        sim.close();
    });

    await test('a name the model lacks is said once, with the names it has', said => {
        const game = makeGame('hash-names');
        const { component } = define(game, { left: 'WheelL', right: 'WheelR' });
        const schema = makeSchema(game, [TURNED, wheelType(0), BODY, marker('Car'), kept('Car_left'), kept('Car_right')]);
        const state = { position: [0, 0, 0], turn: [0, 0, 0, 1], cars: 3, wheels: [wheelRow('Car_left'), wheelRow('Car_right')] };
        const { sim } = load(game, carEmbed(schema, state));
        // Given by its component, as a page of plain JavaScript may
        sim.models(component, () => {
            const model = new Group(), left = new Mesh(), body = new Mesh();
            left.name = 'WheelL';
            body.name = 'Shell';
            return model.add(left, body);
        });
        for (let i = 0; i < 70; i++) sim.frame();
        assert.equal(said.length, 1, said.join('\n'));
        assert.match(said[0], /PWB0011.*Car\.right moves "WheelR".*models\(Car, \.\.\.\).*It has WheelL, Shell\. Give `mesh` one of these names/s);
        sim.close();
    });

    await test('a model of no names is told how to name one', said => {
        const game = makeGame('hash-none');
        const { Car } = define(game, { left: 'WheelL' });
        const schema = makeSchema(game, [TURNED, wheelType(0), BODY, marker('Car'), kept('Car_left')]);
        const { sim } = load(game, carEmbed(schema, { position: [0, 0, 0], turn: [0, 0, 0, 1], wheels: [wheelRow('Car_left')] }));
        sim.models(Car, () => new Mesh());
        sim.frame();
        assert.equal(said.length, 1);
        assert.match(said[0], /Name the wheel's object so \(`wheel\.name = "WheelL"`\), or leave `mesh` out/);
        sim.close();
    });

    await test('a model still being loaded has its wheels moved from the frame it has them', said => {
        const game = makeGame('hash-late');
        const { Car } = define(game, { left: 'WheelL' });
        const schema = makeSchema(game, [TURNED, wheelType(0), BODY, marker('Car'), kept('Car_left')]);
        const state = { position: [1, 0, 0], turn: slant, wheels: [wheelRow('Car_left')] };
        const { sim } = load(game, carEmbed(schema, state));
        const model = new Group();
        sim.models(Car, () => model);
        for (let i = 0; i < 5; i++) sim.frame();
        assert.deepEqual(said, []);
        const loaded = new Group(), left = new Mesh();
        loaded.position.set(0, 0.5, 0);
        left.name = 'WheelL';
        model.add(loaded.add(left));
        const rest = restOf(new Group().add(loaded.clone()), left);
        sim.frame();
        assertPosed(model, left, state, state.wheels[0], rest, 'as it came');
        // Put elsewhere in the model as the game runs
        model.add(left);
        sim.frame();
        assertPosed(model, left, state, state.wheels[0], new Matrix4(), 'moved to the model itself');
        sim.close();
    });

    await test("a model under another's isn't searched: a towed car's wheels are its own", () => {
        const game = makeGame('hash-towed');
        const { Car } = define(game, { left: 'WheelL' });
        const schema = makeSchema(game, [TRANSFORM_TYPE, TURNED, wheelType(1), BODY, marker('Car'), kept('Car_left')]);
        const state = { position: [1, 0, 0], turn: slant, wheels: [wheelRow('Car_left')] };
        const wheels = [];
        const embed = new MockEmbed({
            schema, writeScene: w => {
                // A car, its wheel, the car it tows (under it) and that one's wheel
                w.writeEntities(4, row => (row === 2 ? { parent: 0 } : null));
                w.writeComponent(0, 40, [0, 2], (v, at, row) => [row, 0, 0, 0, 0, 0, 1, 1, 1, 1].forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
                w.writeComponent(4, 0, [2, 0], () => {});
                w.writeComponent(5, 16, [0, 2], (v, at, row) => {
                    v.setUint32(at, 1, true);
                    v.setUint32(at + 8, row + 2, true);
                });
                w.writeComponent(2, 52, [1, 3], (v, at, row) => {
                    const wheel = state.wheels[0];
                    [row, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, wheel.compression].forEach((n, i) => v.setFloat32(at + i * 4, n, true));
                });
            },
        });
        const { sim } = load(game, embed);
        sim.models(Car, () => {
            const model = new Group();
            if (wheels.length) return model; // The second made, which is the one that tows, has none yet
            const left = new Mesh();
            left.name = 'WheelL';
            wheels.push(left);
            return model.add(left);
        });
        for (let i = 0; i < 40; i++) sim.frame();
        assert.equal(wheels[0].position.x, 3, "the towed car's wheel is where its own wheel has it");
        sim.close();
    });

    await test("a horse is posed by its own bones, not by its rider's of the same names", () => {
        const game = makeGame('hash-horse');
        const component = { kind: 'component', name: 'Animator.Animated', game };
        const list = (name, element, offset) => ({ name, type: 'List', kind: 'list', dim: 1, ref: -1, offset, size: 4, element, is: listOf(name === 'pose' ? sized('Bone', 40) : text) });
        const schema = makeSchema(game, [
            TRANSFORM_TYPE, { ...marker('Animator.Animated'), local: 2 },
            { name: 'Animator.Animated.local', kind: 'component', size: 8, fields: [list('pose', 40, 0), list('boneNames', 8, 4)] },
        ]);
        const embed = new MockEmbed({
            schema, writeScene: w => {
                w.writeEntities(2, row => (row === 1 ? { parent: 0 } : null)); // The horse, and who rides it
                w.writeComponent(0, 40, [0, 1], (v, at) => [0, 0, 0, 0, 0, 0, 1, 1, 1, 1].forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
                w.writeComponent(1, 0, [0, 1], () => {});
                const lists = [0, 1].map(row => [
                    w.internBytes(new Uint8Array(new Float32Array([row + 5, 0, 0, 0, 0, 0, 1, 1, 1, 1]).buffer)),
                    w.internBytes(new Uint8Array(new Uint32Array([w.internString('Hips'), 0]).buffer)),
                ]);
                w.writeComponent(2, 8, [0, 1], (v, at, row) => lists[row].forEach((n, i) => v.setUint32(at + i * 4, n, true)), { local: true });
            },
        });
        const { sim } = load(game, embed);
        const bones = [];
        sim.models(component, () => {
            const model = new Group(), body = new SkinnedMesh(), hips = new Bone();
            hips.name = 'Hips';
            bones.push(hips);
            body.bind(new Skeleton([hips]));
            return model.add(hips, body);
        });
        sim.frame();
        assert.deepEqual(bones.map(bone => bone.position.x), [5, 6]);
        sim.close();
    });

    await test("an object whose controller changes is posed by the other's bones, as many of them", () => {
        const game = makeGame('hash-controllers');
        const list = (name, element, offset) => ({ name, type: 'List', kind: 'list', dim: 1, ref: -1, offset, size: 4, element, is: listOf(name === 'pose' ? sized('Bone', 40) : text) });
        const schema = makeSchema(game, [
            TRANSFORM_TYPE, { ...marker('Animator.Animated'), local: 2 },
            { name: 'Animator.Animated.local', kind: 'component', size: 12, fields: [list('pose', 40, 0), list('boneNames', 8, 4),
                { name: 'shownController', type: 'Animator.Controller', kind: 'other', dim: 1, ref: -1, offset: 8, size: 2, element: 0, is: sized('Animator.Controller', 2) }] },
        ]);
        let controller = 1;
        const embed = new MockEmbed({
            schema, writeScene: w => {
                w.writeEntities(1, null);
                w.writeComponent(0, 40, [0], (v, at) => [0, 0, 0, 0, 0, 0, 1, 1, 1, 1].forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
                w.writeComponent(1, 0, [0], () => {});
                const names = controller === 1 ? ['Hips', 'Head'] : ['Head', 'Hips'];
                const lists = [w.internBytes(new Uint8Array(new Float32Array([5, 0, 0, 0, 0, 0, 1, 1, 1, 1, 6, 0, 0, 0, 0, 0, 1, 1, 1, 1]).buffer)),
                    w.internBytes(new Uint8Array(new Uint32Array(names.flatMap(name => [w.internString(name), 0])).buffer))];
                w.writeComponent(2, 12, [0], (v, at) => {
                    lists.forEach((n, i) => v.setUint32(at + i * 4, n, true));
                    v.setUint16(at + 8, controller, true);
                }, { local: true });
            },
        });
        const { sim } = load(game, embed), hips = new Bone(), head = new Bone();
        sim.models({ kind: 'component', name: 'Animator.Animated', game }, () => {
            hips.name = 'Hips';
            head.name = 'Head';
            const model = new Group(), body = new SkinnedMesh();
            body.bind(new Skeleton([hips, head]));
            return model.add(hips, head, body);
        });
        sim.frame();
        assert.deepEqual([hips.position.x, head.position.x], [5, 6]);
        controller = 2;
        sim.frame();
        assert.deepEqual([hips.position.x, head.position.x], [6, 5]);
        sim.close();
    });

    await test('a build whose types are numbered otherwise goes on with the models and their wheels', async () => {
        const game = makeGame('hash-1'), next = makeGame('hash-2');
        const { Car } = define(game, { left: 'WheelL' });
        const before = makeSchema(game, [TURNED, wheelType(0), BODY, marker('Car'), kept('Car_left')]);
        const after = makeSchema(next, [marker('New'), kept('Car_left'), marker('Car'), TRANSFORM_TYPE, BODY, TURNED, wheelType(5)]);
        const state = { position: [1, 0, 0], turn: slant, wheels: [wheelRow('Car_left')] };
        const { sim, scene } = load(game, carEmbed(before, state));
        let made = 0;
        sim.models(Car, () => {
            made++;
            const model = new Group(), left = new Mesh();
            left.name = 'WheelL';
            left.quaternion.setFromAxisAngle(new Vector3(0, 0, 1), 0.4);
            return model.add(left);
        });
        const rest = new Matrix4().makeRotationZ(0.4);
        sim.frame();
        assertPosed(scene.children[0], scene.children[0].children[0], state, state.wheels[0], rest, 'before');
        assert.equal(made, 1);
        const embed = carEmbed(after, state);
        const page = embed.page();
        await sim.reload(next, pageOver({ ...page.exports(), purr_page_checkpoint_load: () => 0 }, page.frame));
        state.wheels[0].angle = 9;
        sim.frame();
        sim.frame();
        assert.equal(scene.children.length, 1, 'the car is still shown');
        assertPosed(scene.children[0], scene.children[0].children[0], state, state.wheels[0], rest, 'after');
        sim.close();
    });
} finally {
    restoreWindow();
}
console.log(`${passed} passed`);
