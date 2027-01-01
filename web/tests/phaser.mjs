// @purrnet/phaser, held to a match in memory with the real Phaser running headless: its places, parents that can't hold
// children, what happens to the models of entities that are gone, its camera and its scene's end. A stand-in page gives
// Phaser the little of a browser it starts with.
//
//   node web/tests/phaser.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';

const nothing = () => {};
const element = () => ({ style: {}, width: 0, height: 0, addEventListener: nothing, removeEventListener: nothing, setAttribute: nothing,
    appendChild: nothing, canPlayType: () => '', getBoundingClientRect: () => ({ x: 0, y: 0, left: 0, top: 0, width: 1280, height: 720 }),
    getContext: () => context });
const context = new Proxy(nothing, { get: (_, key) => (key === Symbol.toPrimitive ? () => 0 : key === 'data' ? [0, 0, 0, 0] : context),
    apply: () => context, set: () => true });
globalThis.document = { pointerLockElement: null, readyState: 'complete', documentElement: element(), body: element(),
    createElement: element, addEventListener: nothing, removeEventListener: nothing, getElementById: () => null };
globalThis.window = { innerWidth: 1280, innerHeight: 720, document, navigator: { userAgent: 'node', getGamepads: () => [] }, performance,
    location: { protocol: 'http:' }, addEventListener: nothing, removeEventListener: nothing, dispatchEvent: () => true, focus: nothing };
globalThis.screen = {};
globalThis.HTMLElement = globalThis.HTMLCanvasElement = globalThis.HTMLVideoElement = class {};
globalThis.Image = class { width = 1; height = 1; set src(_) { setTimeout(() => this.onload?.()); } };
window.requestAnimationFrame = next => setTimeout(next, 16);
window.cancelAnimationFrame = clearTimeout;

const { default: Phaser } = await import('phaser');
const { match, near, passes, riderClass, test } = await import('./binding_match.mjs');
const { Simulation } = await import('@purrnet/phaser');

const UNIT = 32;
/** A scene of a game of its own, once it's created. */
const newScene = () => new Promise(ready => new Phaser.Game({ type: Phaser.HEADLESS, width: 1280, height: 720, banner: false,
    audio: { noAudio: true }, scene: { create() { ready(this); } } }));
const sprite = scene => scene.add.sprite(0, 0, '__WHITE');
/** Where Phaser draws a model, in the match's units, y up. */
const drawn = model => { const m = model.getWorldTransformMatrix(); return [m.tx / UNIT, -m.ty / UNIT]; };

try {
    await test('the match in units with y up is pixels with y down, through a Container that is a parent', async () => {
        const { game, schema, state, component, page } = match('phaser'), scene = await newScene(), seen = [];
        const Rider = riderClass(game, component('Rider'), seen);
        const sim = Simulation.create(game, page, schema, { scene, pixelsPerUnit: UNIT });
        sim.models(Rider, () => sprite(scene));
        sim.models(component('Rig'), () => scene.add.container());
        sim.models(component('Crate'), () => sprite(scene));
        sim.frame();
        const [rider] = sim.entities(Rider), [rig] = sim.entities(component('Rig')), [crate] = sim.entities(component('Crate'));
        const model = sim.modelOf(rider), under = sim.modelOf(rig), box = sim.modelOf(crate);
        assert.deepEqual(seen, [model], '@view is called with the page\'s own model');
        assert.equal(model.parentContainer, under);
        near(drawn(model), [10, 6], 'the rider, turned and scaled by its rig');
        near(drawn(box), [-4, 5], 'the crate');
        near([box.rotation], [-Math.PI / 2], 'a quarter turn, counterclockwise on the screen');
        state.riding = false;
        state.reversed = true;
        state.crate = false;
        sim.frame();
        assert.equal(box.scene, undefined, 'a model goes for good with its entity: Phaser would keep running it');
        assert.equal(model.parentContainer, null);
        const running = scene.sys.updateList;
        assert.ok(scene.children.exists(model) && [...running._active, ...running._pending].includes(model), 'its animations go on');
        near(drawn(model), [3, 0], 'the rider, off its rig');
        near(drawn(under), [13, 0], 'the rig, now carried by a Sprite, which holds no children of its own');
        assert.equal(sim.modelOf(rig), under);
        state.riding = true;
        state.reversed = false;
        sim.frame();
        assert.equal(model.parentContainer, under, 'and back again');
        near(drawn(model), [10, 6], 'the rider, back on its rig');
        sim.close();
        assert.equal(scene.children.list.length, 0, 'close takes everything out');
    });

    await test("a Sprite that is a parent carries its children as it hides, fades and changes depth, and stays its page's", async () => {
        const { game, schema, component, page } = match('phaser-sprite'), scene = await newScene();
        const sim = Simulation.create(game, page, schema, { scene, pixelsPerUnit: UNIT });
        const Rider = component('Rider'), Rig = component('Rig');
        sim.models(Rider, () => sprite(scene));
        sim.models(Rig, () => sprite(scene).setDepth(7));
        sim.frame();
        const model = sim.modelOf(sim.entities(Rider)[0]), under = sim.modelOf(sim.entities(Rig)[0]);
        near(drawn(model), [10, 6], 'the rider on a Sprite');
        assert.equal(under.parentContainer, null, "the page's Sprite stays where the page put it");
        assert.equal(model.parentContainer.depth, 7);
        under.setVisible(false).setAlpha(0.5);
        sim.frame();
        assert.equal(model.parentContainer.visible, false);
        assert.equal(model.parentContainer.alpha, 0.5);
        const parent = model.parentContainer;
        sim.frame();
        assert.equal(model.parentContainer, parent, 'it isn\'t put in again each frame');
        sim.close();
        assert.equal(scene.children.list.length, 0);
    });

    await test('a model the page put in a Layer stays in it, and another is made for one the page destroyed', async () => {
        const { game, schema, state, component, page } = match('phaser-layer'), scene = await newScene();
        const sim = Simulation.create(game, page, schema, { scene, pixelsPerUnit: UNIT }), layer = scene.add.layer();
        const Crate = component('Crate'), Rig = component('Rig');
        sim.models(Crate, () => { const box = sprite(scene); layer.add(box); return box; });
        sim.models(Rig, () => sprite(scene));
        sim.frame();
        const box = sim.modelOf(sim.entities(Crate)[0]), rig = sim.modelOf(sim.entities(Rig)[0]);
        assert.equal(box.displayList, layer);
        const rider = component('Rider');
        sim.models(rider, () => sprite(scene));
        sim.frame();
        const model = sim.modelOf(sim.entities(rider)[0]), count = scene.children.list.length;
        for (const lost of [rig, model]) {
            lost.destroy();
            sim.frame();
            const made = sim.modelOf(sim.entities(lost === rig ? Rig : rider)[0]);
            assert.notEqual(made, lost);
            assert.ok(made.scene, 'another is made');
            const now = sim.modelOf(sim.entities(rider)[0]);
            assert.ok(now.scene && now.parentContainer);
            if (lost === rig) assert.equal(now, model, 'and carries what the last one did');
            near(drawn(now), [10, 6], 'the rider, where it was');
            assert.equal(scene.children.list.length, count, 'nothing is left of the last one');
        }
        state.crate = false;
        sim.frame();
        assert.equal(layer.list.length, 0);
        sim.close();
    });

    await test('its main camera is the one an input asks: scrolled, zoomed and turned', async () => {
        const { game, schema, page } = match('phaser-camera'), scene = await newScene();
        const sim = Simulation.create(game, page, schema, { scene, pixelsPerUnit: UNIT }), camera = scene.cameras.main;
        camera.setZoom(2).setScroll(300, -200).setRotation(0.4);
        camera.preRender();
        sim.frame();
        const m = sim.cameraToWorld;
        for (const [x, y] of [[-1, -1], [1, -1], [1, 1], [-1, 1], [0, 0], [0.5, -0.25]]) {
            const at = camera.getWorldPoint((x + 1) / 2 * 1280, (1 - y) / 2 * 720);
            near([m[0] * x + m[4] * y + m[12], m[1] * x + m[5] * y + m[13]], [at.x / UNIT, -at.y / UNIT], `clip (${x}, ${y})`);
        }
        sim.close();
    });

    await test('a match that counts in pixels is drawn as it is, and its camera is the same one', async () => {
        const { game, schema, component, page } = match('phaser-pixels', { pixels: 100 }), scene = await newScene();
        assert.throws(() => Simulation.checkOwnOptions({ scene, pixelsPerUnit: 100 }, game),
            error => error.code === 'PWB0010' && /The match counts in pixels already\. Remove pixelsPerUnit/.test(error.message));
        const sim = Simulation.create(game, page, schema, { scene }), camera = scene.cameras.main;
        sim.models(component('Rider'), () => sprite(scene));
        sim.models(component('Rig'), () => scene.add.container());
        sim.models(component('Crate'), () => sprite(scene));
        camera.setZoom(2).setScroll(300, -200).setRotation(0.4);
        camera.preRender();
        sim.frame();
        const [crate, rider, rig] = ['Crate', 'Rider', 'Rig'].map(kind => sim.modelOf(sim.entities(component(kind))[0]));
        near([crate.x, crate.y, crate.rotation], [-4, 5, Math.PI / 2], 'the crate, a quarter turn clockwise on the screen');
        near([rig.x, rig.y, rig.rotation], [10, 0, Math.PI / 2], 'the rig');
        const placed = rider.getWorldTransformMatrix(), m = sim.cameraToWorld;
        near([placed.tx, placed.ty], [10, 6], 'the rider, turned and scaled by its rig');
        for (const [x, y] of [[-1, -1], [1, -1], [1, 1], [-1, 1], [0, 0], [0.5, -0.25]]) {
            const at = camera.getWorldPoint((x + 1) / 2 * 1280, (1 - y) / 2 * 720);
            near([m[0] * x + m[4] * y + m[12], m[1] * x + m[5] * y + m[13]], [at.x, at.y], `clip (${x}, ${y})`);
        }
        sim.close();
    });

    await test('the match ends with its scene, and refusals say what to give', async () => {
        const { game, schema, page, component } = match('phaser-end'), scene = await newScene(), other = await newScene();
        const sim = Simulation.create(game, page, schema, { scene, pixelsPerUnit: UNIT });
        sim.models(component('Crate'), () => ({}));
        assert.throws(() => sim.frame(), error => error.code === 'PWB0011' && /must return a Phaser game object/.test(error.message));
        scene.sys.events.emit('shutdown');
        sim.frame(); // The scene's update may still call it
        assert.throws(() => sim.entities(component('Crate')), /close/);
        assert.throws(() => Simulation.checkOwnOptions({}), error => error.code === 'PWB0011' && /needs a scene/.test(error.message));
        assert.throws(() => Simulation.checkOwnOptions({ scene: new Phaser.Scene('early') }), /in its create\(\)/);
        assert.throws(() => Simulation.checkOwnOptions({ scene: other, pixelsPerUnit: 0 }), error => error.code === 'PWB0010');
    });
} finally {
    if (!process.exitCode) console.log(`phaser: ${passes()} passed`);
    process.exit(); // The games' loops go on
}
