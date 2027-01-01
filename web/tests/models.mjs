// A renderer that isn't Three.js: @purrnet/cheetah/binding's ModelSimulation (web/packages/cheetah/src/models.ts) shows a
// match with a renderer of this test's own, plain objects, and with PixiJS through @purrnet/pixi. Each is held
// to where the match has every entity, through parents, their reversal, a parent with no model, removal and @view.
//
//   node web/tests/models.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { readdirSync, readFileSync } from 'node:fs';
import { ensureMockWindow } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();
const { defineEntity, Physics3D, Simulated } = await import('@purrnet/cheetah');
const { bindEntity, bindSimulated, ModelSimulation } = await import('@purrnet/cheetah/binding');
const { list: listOf, MockEmbed, sized, text, TRANSFORM_TYPE } = await import('./mock_embed.mjs');
const { at, crate, match, matchOf, near, passes, QUARTER, riderClass, test } = await import('./binding_match.mjs');

/** The smallest renderer: a tree of plain objects. */
class PlainSimulation extends ModelSimulation {
    root = { name: 'root', parent: null };
    modelKind = 'a plain node';
    isModel(value) { return !!value && typeof value === 'object' && 'parent' in value; }
    makeGroup() { return { name: 'group', parent: null }; }
    modelParent(model) { return model.parent; }
    attach(parent, model) { model.parent = parent; }
    detach(model) { model.parent = null; }
    move(model, ...pose) { model.pose = pose; }
    resize(model, ...scale) { model.scale = scale; }
    static create(game, page, schema, options) { return new PlainSimulation(game, page, schema, options); }
}

try {
    await test("a renderer of the page's own shows, parents, places and removes models", () => {
        const { game, schema, state, component, page } = match('plain');
        const seen = [];
        const Rider = riderClass(game, component('Rider'), seen);
        const sim = PlainSimulation.create(game, page, schema, {});
        try {
            sim.models(Rider, () => ({ name: 'rider', parent: null }));
            sim.models(component('Crate'), () => ({ name: 'crate', parent: null }));
            assert.throws(() => sim.models(Rider, () => ({})), /called twice/);
            sim.frame();
            const [rider] = sim.entities(Rider), [rig] = sim.entities(component('Rig')), [crate] = sim.entities(component('Crate'));
            const model = sim.modelOf(rider);
            assert.equal(model.name, 'rider');
            assert.deepEqual(seen, [model], '@view is called with the renderer\'s own model');
            // The Rig has no model of the page's: a group stands for it, which carries the Rider
            assert.equal(sim.modelOf(rig), undefined);
            assert.equal(model.parent.name, 'group');
            assert.equal(model.parent.parent, sim.root);
            near(model.parent.pose, [10, 0, 0, ...QUARTER], 'the group');
            near(model.parent.scale, [2, 2, 1], "the group's size");
            near(model.pose, [3, 0, 0, 0, 0, 0, 1], 'the rider, in its parent');
            near(sim.modelOf(crate).pose, [-4, 5, 0, ...QUARTER], 'a 2D body');
            assert.equal(sim.modelOf(crate).scale, undefined, "a body has no size, so the page's own stays");
            const box = sim.modelOf(crate);
            state.crate = false;
            sim.frame();
            assert.equal(box.parent, null, 'gone with its entity');
            state.riding = false;
            sim.frame();
            assert.equal(model.parent, sim.root);
        } finally { sim.close(); }
        assert.equal(sim.root.parent, null);
    });

    await test("what the page does to a model is undone at the next frame, and a root put in another's place is followed", () => {
        const { game, schema, component, page } = match('undone');
        const sim = PlainSimulation.create(game, page, schema, {});
        try {
            const made = { Rider: 0, Rig: 0 };
            for (const type of ['Rider', 'Rig']) sim.models(component(type), () => (made[type]++, { name: type, parent: null }));
            sim.frame();
            const rider = sim.modelOf(sim.entities(component('Rider'))[0]), rig = sim.modelOf(sim.entities(component('Rig'))[0]);
            const { pose, scale } = rider;
            Object.assign(rider, { parent: { name: 'elsewhere', parent: null }, pose: null, scale: null });
            rig.parent = null;
            sim.frame();
            assert.equal(rider.parent, rig);
            assert.equal(rig.parent, sim.root);
            assert.deepEqual([rider.pose, rider.scale], [pose, scale]);
            sim.root = { name: 'another root', parent: null };
            sim.frame();
            assert.equal(rig.parent, sim.root);
            assert.deepEqual(made, { Rider: 1, Rig: 1 });
        } finally { sim.close(); }
    });

    await test('an entity that has another component is shown by the call for that one, and one a group stood for gets its model', () => {
        const { game, schema, state, component, page } = matchOf('other-component');
        const sim = PlainSimulation.create(game, page, schema, {});
        try {
            for (const kind of ['Crate', 'Barrel']) sim.models(component(kind), () => ({ name: kind, parent: null }));
            const turns = crate(at(1)), carries = crate(at(2), []), carried = crate(at(3), ['Crate'], carries);
            state.all = [turns, carries, carried];
            sim.frame();
            const was = sim.modelOf(sim.entities(component('Crate'))[0]);
            assert.equal(was.name, 'Crate');
            turns.kinds = ['Barrel'];
            carries.kinds = ['Barrel'];
            sim.frame();
            const [is, carrier] = sim.entities(component('Barrel')).map(entity => sim.modelOf(entity));
            assert.equal(is.name, 'Barrel');
            assert.equal(was.parent, null, 'the model it had is taken away');
            assert.equal(carrier.name, 'Barrel');
            assert.equal(sim.modelOf(sim.entities(component('Crate'))[0]).parent, carrier);
            turns.kinds = ['Crate', 'Barrel'];
            sim.frame();
            assert.equal(sim.modelOf(sim.entities(component('Crate'))[0]).name, 'Crate', 'the first call wins');
        } finally { sim.close(); }
    });

    await test('another class at the identity of an entity is another entity: its object, its model and its views are new', () => {
        const { game, schema, state, component, page } = matchOf('other-class', ['Unit', 'Harvester', 'Tower']);
        const viewed = [];
        const bound = (type, name) => {
            bindSimulated(type, { name, game, component: component(name), fields: {}, staticFields: {}, commands: {}, views: ['show'], heard: [], shown: [] });
            return type;
        };
        const Unit = bound(class Unit extends Simulated { show(model) { viewed.push(`${this.constructor.name} ${model.name}`); } }, 'Unit');
        const Harvester = bound(class Harvester extends Unit {}, 'Harvester');
        const Tower = bound(class Tower extends Simulated { show(model) { viewed.push(`Tower ${model.name}`); } }, 'Tower');
        const sim = PlainSimulation.create(game, page, schema, {});
        try {
            sim.models(Unit, of => ({ name: `a ${of.constructor.name}'s`, parent: null }));
            sim.models(Tower, () => ({ name: "a Tower's", parent: null }));
            const turns = crate(at(1), ['Unit']), stays = crate(at(2), ['Unit']), child = crate(at(3), ['Tower'], turns);
            state.all = [turns, stays, child];
            sim.frame();
            const [unit, other] = sim.entities(Unit), kept = sim.modelOf(other), under = sim.modelOf(unit);
            assert.deepEqual(viewed.splice(0), ["Unit a Unit's", "Unit a Unit's", "Tower a Tower's"]);
            const turn = (kinds, type, name) => {
                const [before] = sim.entities(turns.kinds[turns.kinds.length - 1] === 'Tower' ? Tower : Unit), model = sim.modelOf(before);
                turns.kinds = kinds;
                sim.frame();
                const is = sim.entities(type).find(one => one.position.x === 1);
                assert.ok(is instanceof type && is.constructor === type && is !== before);
                assert.equal(before.alive, false, 'who held the one there was is told');
                assert.equal(sim.modelOf(is).name, name);
                assert.equal(model.parent, null);
                assert.ok(viewed.splice(0).includes(`${type.name} ${name}`));
                assert.equal(sim.modelOf(sim.entities(Tower).find(one => one.position.x !== 1)).parent, sim.modelOf(is), 'what is under it goes along');
                assert.equal(sim.modelOf(other), kept, 'the rest stay');
            };
            turn(['Unit', 'Harvester'], Harvester, "a Harvester's");
            turn(['Unit'], Unit, "a Unit's");
            turn(['Tower'], Tower, "a Tower's");
            const [tower] = sim.entities(Tower);
            turns.kinds = [];
            sim.frame();
            assert.equal(tower.alive, false, 'none of them any more');
            assert.equal(under.parent, null);
            assert.equal(other.alive, true);
            for (let i = 0; i < 3; i++) sim.frame();
            assert.equal(sim.entities(Unit)[0], other);
        } finally { sim.close(); }
    });

    await test("a frame's handlers find each model made and placed, that of one which is gone too, and views run after them", () => {
        const { game, schema, state, component, page } = matchOf('order');
        const said = [], posed = object => { const model = sim.modelOf(object); return model && `${model.name} at ${model.pose[0]}`; };
        class Crate extends Simulated {
            ended() { said.push(`handler: ${posed(this)}, ${this.alive ? 'here' : 'gone'}`); }
            show(model) { said.push(`view: ${model.name} at ${model.pose[0]}`); }
        }
        bindSimulated(Crate, { name: 'Crate', game, component: component('Crate'), fields: {}, staticFields: {}, commands: {}, views: ['show'],
            heard: [{ event: 'Ended', method: 'ended', verified: false, isStatic: false, eventParam: false }], shown: [] });
        const sim = PlainSimulation.create(game, page, schema, {});
        try {
            let made = 0;
            sim.models(Crate, () => ({ name: `model ${++made}`, parent: null }));
            const a = crate(at(1)), b = crate(at(2));
            state.all = [a];
            state.heard = [['Ended', a]];
            sim.frame();
            assert.deepEqual(said.splice(0), ['handler: model 1 at 1, here', 'view: model 1 at 1'], 'made in the frame it is heard in');
            a.place = at(5);
            state.all = [b, a]; // Another at the row it had
            sim.frame();
            assert.deepEqual(said.splice(0), ['handler: model 1 at 5, here', 'view: model 1 at 5', 'view: model 2 at 2']);
            const model = sim.modelOf(sim.entities(Crate)[1]);
            state.all = [b];
            sim.frame();
            assert.deepEqual(said.splice(0), ['handler: model 1 at 5, gone', 'view: model 2 at 2'], 'where it was last');
            assert.equal(model.parent, null, 'taken away once it was heard');
        } finally { sim.close(); }
    });

    await test('models refuses what the renderer has no use for, by its own name for a model', () => {
        const { game, schema, component, page } = match('refused');
        const sim = PlainSimulation.create(game, page, schema, {});
        try {
            sim.models(component('Crate'), () => 'a crate');
            assert.throws(() => sim.frame(), error => error.code === 'PWB0011' && /must return a plain node, not/.test(error.message));
        } finally { sim.close(); }
    });

    await test("a renderer whose binding moves no wheels says so of a wheel's `mesh`, once", () => {
        const { game, schema, component, page } = match('wheels');
        const Crate = defineEntity({ left: new Physics3D.WheelCollider({ mesh: 'WheelL' }), right: new Physics3D.WheelCollider({}) });
        bindEntity(Crate, { name: 'Crate', game, component: component('Crate'), views: [],
            slots: ['left', 'right'].map(key => ({ key, kind: 'component', componentName: 'Box3D.Wheel', part: `Crate_${key}` })) });
        const said = [], error = console.error;
        console.error = text => said.push(text);
        const sim = PlainSimulation.create(game, page, schema, {});
        try {
            sim.models(Crate, () => ({ name: 'crate', parent: null }));
            sim.frame();
            sim.frame();
        } finally { console.error = error; sim.close(); }
        assert.equal(said.length, 1);
        assert.match(said[0], /Crate\.left moves "WheelL", and this renderer's binding moves no wheels\. Leave `mesh` out/);
    });

    const { Container } = await import('pixi.js');
    const { Simulation: PixiSimulation } = await import('@purrnet/pixi');

    await test('PixiJS: the match in units with y up is pixels with y down, through parents and their reversal', () => {
        const { game, schema, state, component, page } = match('pixi');
        const seen = [];
        const Rider = riderClass(game, component('Rider'), seen);
        const stage = new Container(), scene = stage.addChild(new Container());
        const sim = PixiSimulation.create(game, page, schema, { scene, pixelsPerUnit: 32 });
        const placed = (model, at, what) => {
            const p = model.toGlobal({ x: 0, y: 0 });
            near([p.x, p.y], [at.x * 32, -at.y * 32], what);
        };
        try {
            sim.models(Rider, () => new Container());
            sim.models(component('Rig'), () => new Container());
            sim.models(component('Crate'), () => new Container());
            sim.frame();
            const [rider] = sim.entities(Rider), [rig] = sim.entities(component('Rig')), [crate] = sim.entities(component('Crate'));
            const model = sim.modelOf(rider), under = sim.modelOf(rig);
            assert.deepEqual(seen, [model]);
            assert.equal(model.parent, under);
            near([rider.position.x, rider.position.y], [10, 6], 'the match has the rider at');
            placed(model, rider.position, 'the rider, turned and scaled by its rig');
            near([under.rotation], [-Math.PI / 2], 'a quarter turn, counterclockwise on the screen');
            placed(sim.modelOf(crate), { x: -4, y: 5 }, 'the crate');
            sim.modelOf(crate).destroy();
            sim.frame();
            assert.equal(sim.modelOf(crate).destroyed, false, 'another is made for one the page destroyed');
            placed(sim.modelOf(crate), { x: -4, y: 5 }, 'where that was');
            state.riding = false;
            state.reversed = true;
            sim.frame();
            assert.equal(under.parent, model);
            assert.equal(model.parent, scene);
            // The rider stands at (3, 0) in its own right, and the rig 10 from it
            placed(under, { x: 13, y: 0 }, 'the rig, now carried by the rider');
        } finally { sim.close(); }
        assert.equal(scene.children.length, 0, 'close takes every model out');
    });

    await test("PixiJS: the scene's place on the canvas is the camera the match's input asks", () => {
        const { game, schema, page } = match('pixi-camera');
        const stage = new Container(), scene = stage.addChild(new Container());
        const sim = PixiSimulation.create(game, page, schema, { scene, pixelsPerUnit: 32 });
        try {
            // The mock's window is 1280 by 720. The scene is moved, turned and drawn twice as large
            scene.scale.set(2);
            scene.rotation = 0.4;
            scene.position.set(300, 500);
            sim.frame();
            const m = sim.cameraToWorld;
            // Each corner of clip space and its middle is where PixiJS says that pixel is in the scene
            for (const [x, y] of [[-1, -1], [1, -1], [1, 1], [-1, 1], [0, 0], [0.5, -0.25]]) {
                const at = scene.toLocal({ x: (x + 1) / 2 * 1280, y: (1 - y) / 2 * 720 });
                near([m[0] * x + m[4] * y + m[12], m[1] * x + m[5] * y + m[13]], [at.x / 32, -at.y / 32], `clip (${x}, ${y})`);
            }
            const middle = scene.toLocal({ x: 640, y: 360 });
            near([...sim.cameraPlace], [middle.x / 32, -middle.y / 32, 10, 0, 0, -1], 'the camera, looking down -z');
        } finally { sim.close(); }
    });

    await test('PixiJS: a match that counts in pixels is drawn as it is, and its camera is the same one', () => {
        const { game, schema, component, page } = match('pixi-pixels', { pixels: 100 });
        const stage = new Container(), scene = stage.addChild(new Container());
        assert.throws(() => PixiSimulation.checkOwnOptions({ scene, pixelsPerUnit: 100 }, game),
            error => error.code === 'PWB0010' && /The match counts in pixels already\. Remove pixelsPerUnit/.test(error.message));
        const sim = PixiSimulation.create(game, page, schema, { scene });
        try {
            for (const kind of ['Rider', 'Rig', 'Crate']) sim.models(component(kind), () => new Container());
            sim.frame();
            const [crate, rider, rig] = ['Crate', 'Rider', 'Rig'].map(kind => sim.modelOf(sim.entities(component(kind))[0]));
            near([crate.x, crate.y, crate.rotation], [-4, 5, Math.PI / 2], 'the crate, a quarter turn clockwise on the screen');
            near([rig.x, rig.y, rig.rotation], [10, 0, Math.PI / 2], 'the rig');
            const at = rider.toGlobal({ x: 0, y: 0 });
            near([at.x, at.y], [10, 6], 'the rider, turned and scaled by its rig');
            scene.scale.set(2);
            scene.rotation = 0.4;
            scene.position.set(300, 500);
            sim.frame();
            const m = sim.cameraToWorld;
            for (const [x, y] of [[-1, -1], [1, -1], [1, 1], [-1, 1], [0, 0], [0.5, -0.25]]) {
                const at = scene.toLocal({ x: (x + 1) / 2 * 1280, y: (1 - y) / 2 * 720 });
                near([m[0] * x + m[4] * y + m[12], m[1] * x + m[5] * y + m[13]], [at.x, at.y], `clip (${x}, ${y})`);
            }
            const middle = scene.toLocal({ x: 640, y: 360 });
            near([...sim.cameraPlace], [middle.x, middle.y, -10, 0, 0, 1], 'the camera, looking along +z, as y goes down');
        } finally { sim.close(); }
    });

    await test("a rig saved while the match runs moves the bones it names now", () => {
        const game = { name: 'rig', typesHash: 'rig', runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
        const list = (name, offset, of) => ({ name, type: 'List', kind: 'list', dim: 1, ref: -1, offset, size: 8, element: of.size, is: listOf(of) });
        const schema = { typesHash: 'rig', enums: [], types: [TRANSFORM_TYPE,
            { name: 'Rider', kind: 'component', size: 4, fields: [] },
            { name: 'Animator.Animated', kind: 'component', size: 4, local: 3, fields: [] },
            { name: 'Animator.Animated.local', kind: 'local', size: 16, fields: [list('pose', 0, sized('Bone', 40)), list('boneNames', 8, text)] }] };
        let names = ['Arm', 'Leg'];
        const poses = [[1, 0, 0, 0, 0, 0, 1, 1, 1, 1], [2, 0, 0, 0, 0, 0, 1, 1, 1, 1]], [first, second] = poses.map(pose => pose.slice(0, 7));
        const embed = new MockEmbed({ schema, writeScene(w) {
            w.writeEntities(1);
            w.writeComponent(1, 4, [0], () => {});
            w.writeComponent(2, 4, [0], () => {});
            const pose = w.internBytes(new Uint8Array(new Float32Array(poses.flat()).buffer));
            const texts = new Uint32Array(names.flatMap(name => [w.internString(name), 0]));
            const said = w.internBytes(new Uint8Array(texts.buffer));
            w.writeComponent(3, 16, [0], (v, at) => {
                v.setUint32(at, pose, true);
                v.setUint32(at + 8, said, true);
            }, { local: true });
        } });
        const bones = { Arm: { name: 'Arm', parent: null }, Leg: { name: 'Leg', parent: null } };
        class Rigged extends PlainSimulation {
            bonesOf() { return new Map(Object.entries(bones)); }
        }
        const sim = new Rigged(game, embed.page(), schema, {});
        try {
            sim.models({ kind: 'component', name: 'Rider', game }, () => ({ name: 'rider', parent: null }));
            sim.frame();
            near(bones.Arm.pose, first, 'the arm');
            near(bones.Leg.pose, second, 'the leg');
            names = ['Leg', 'Arm']; // The model was exported again, its bones the other way around
            embed.setLayout(schema, 0x77n);
            sim.frame();
            near(bones.Leg.pose, first, 'the leg, first now');
            near(bones.Arm.pose, second, 'the arm, second now');
        } finally { sim.close(); }
    });

    await test('@purrnet/cheetah imports no renderer', () => {
        const src = new URL('../packages/cheetah/src/', import.meta.url);
        for (const file of readdirSync(src)) {
            const text = readFileSync(new URL(file, src), 'utf8');
            assert.doesNotMatch(text, /from "(three|pixi\.js|phaser|@purrnet\/(three|pixi|phaser))[^"]*"/, `${file} imports a renderer`);
        }
    });
} finally {
    restoreWindow?.();
}
if (!process.exitCode) console.log(`models: ${passes()} passed`);
