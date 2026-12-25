// @purrnet/r3f against React Three Fiber itself, in Node with no WebGL: a match in memory (binding_match.mjs) shown by
// React components, in StrictMode, which mounts everything twice.
//
//   node web/tests/r3f.mjs
import assert from 'node:assert/strict';
import { match, near, passes, riderClass, test } from './binding_match.mjs';
import { MockEmbed, TRANSFORM_TYPE, list as listOf, sized, text } from './mock_embed.mjs';

globalThis.IS_REACT_ACT_ENVIRONMENT = true;
globalThis.window ??= Object.assign(new EventTarget(), { innerWidth: 800, innerHeight: 600, document: { pointerLockElement: null } });
const React = await import('react');
const THREE = await import('three');
const { act, createRoot, extend, useFrame } = await import('@react-three/fiber');
extend(THREE); // Which <Canvas> does
const { Simulation: ThreeSimulation } = await import('@purrnet/three');
const { Entities, Simulation, useMatch, useSimulation } = await import('@purrnet/r3f');
const h = React.createElement;

/** A Canvas's root, with a renderer that draws nothing. `draw` is one frame. */
async function canvas(extra = {}) {
    const element = Object.assign(new EventTarget(), { style: {}, width: 800, height: 600, clientWidth: 800, clientHeight: 600,
        getBoundingClientRect: () => ({ left: 0, top: 0, width: 800, height: 600 }) });
    const gl = { domElement: element, render() {}, setSize() {}, setPixelRatio() {}, dispose() {}, shadowMap: {}, xr: { addEventListener() {}, removeEventListener() {} } };
    const root = createRoot(element);
    await root.configure({ gl, frameloop: 'never', size: { width: 800, height: 600, top: 0, left: 0 }, ...extra });
    let store, at = 0;
    return {
        render: async node => { await act(async () => { store = root.render(h(React.StrictMode, null, node)); }); },
        draw: async () => { await act(async () => { store.getState().advance(at += 1 / 60); }); },
        unmount: async () => { await act(async () => { root.unmount(); }); },
        get state() { return store.getState(); },
    };
}

/** Simulation.load with the match in memory in place of a program, and the rule of one a page. */
function loading(m) {
    const loads = { open: 0, times: 0, options: null };
    ThreeSimulation.load = async function (game, options) {
        assert.equal(loads.open, 0, 'loaded while another is open');
        loads.open++;
        loads.times++;
        loads.options = options;
        await Promise.resolve();
        const sim = this.create(game, m.page, m.schema, options);
        const close = sim.close;
        sim.close = () => { if (!sim.over) loads.open--; sim.over = true; close.call(sim); };
        return sim;
    };
    return loads;
}

await test("each entity's React children are in the model the match moves, and go with it", async () => {
    const m = match('r3f-entities'), seen = [], loads = loading(m);
    const Rider = riderClass(m.game, m.component('Rider'), seen);
    const mounted = [], left = [], renders = [];
    const Model = ({ name }) => {
        renders.push(name);
        React.useEffect(() => { mounted.push(name); return () => left.push(name); }, []);
        return h('mesh', { name });
    };
    const view = await canvas();
    await view.render(h(Simulation, { game: m.game, relay: 'here' },
        h(Entities, { of: Rider }, rider => h(Model, { name: rider instanceof Rider ? 'rider' : 'not a Rider' })),
        h(Entities, { of: m.component('Rig') }, () => h(Model, { name: 'rig' })),
        h(Entities, { of: m.component('Crate') }, () => h(Model, { name: 'crate' }))));
    assert.equal(loads.open, 1);
    assert.equal(loads.options.relay, 'here');
    assert.equal(loads.options.canvas, view.state.gl.domElement);
    assert.ok(!('children' in loads.options) && !('game' in loads.options));
    await view.draw();
    const find = name => view.state.scene.getObjectByName(name);
    view.state.scene.updateMatrixWorld(true);
    near(find('rider').getWorldPosition(new THREE.Vector3()).toArray(), [10, 6, 0], 'the rider on the rig');
    near(find('crate').getWorldPosition(new THREE.Vector3()).toArray(), [-4, 5, 0], 'the crate');
    assert.equal(find('rider').parent, seen.at(-1), "its @view gets the group the children are in");
    const before = renders.length;
    for (let i = 0; i < 5; i++) await view.draw();
    assert.equal(renders.length, before, 'a frame renders no component');
    m.state.crate = false;
    await view.draw();
    assert.equal(find('crate'), undefined);
    assert.equal(left.filter(name => name === 'crate').length, mounted.filter(name => name === 'crate').length);
    assert.equal(renders.length, before, "another entity's end renders none of the rest");
    m.state.crate = true;
    await view.draw();
    assert.ok(find('crate'), 'one that comes back is made again');
    await view.unmount();
    assert.equal(loads.open, 0, 'the match closes with <Simulation>');
});

await test('the hooks: nothing until it loads, then a render when what they read changes', async () => {
    const m = match('r3f-hooks'), order = [], read = [];
    loading(m);
    const Hud = () => { // Outside <Simulation>, as a page's HUD is outside <Canvas>
        read.push(useMatch(sim => sim.entities(m.component('Crate')).length));
        return null;
    };
    const lists = [];
    const List = () => { lists.push(useMatch(sim => sim.entities(m.component('Rider')))); return null; };
    const Inside = () => {
        const sim = useSimulation();
        assert.ok(sim, 'a child of <Simulation> renders once it has loaded');
        useFrame(() => order.push(sim.entities(m.component('Crate')).length));
        return null;
    };
    const view = await canvas();
    await view.render(h(React.Fragment, null, h(Hud), h(List),
        h(Simulation, { game: m.game, fallback: h('mesh', { name: 'loading' }) }, h(Inside))));
    assert.equal(read[0], undefined);
    assert.equal(view.state.scene.getObjectByName('loading'), undefined, 'the fallback is gone');
    await view.draw();
    assert.equal(read.at(-1), 1);
    const renders = read.length, listed = lists.length;
    for (let i = 0; i < 5; i++) await view.draw();
    assert.equal(read.length, renders, 'the same value renders nothing');
    assert.equal(lists.length, listed, 'nor does an array of the same entities');
    m.state.crate = false;
    await view.draw();
    assert.equal(read.at(-1), 0);
    assert.equal(order.at(-1), 0, "a child's useFrame runs after the match's frame");
    await view.unmount();
});

await test('<Entities> can go and come back, and a second one for a class is refused', async () => {
    const m = match('r3f-again'), Crate = m.component('Crate');
    loading(m);
    const crates = h(Entities, { of: Crate, key: 'crates' }, () => h('mesh', { name: 'crate' }));
    const view = await canvas(), page = on => h(Simulation, { game: m.game }, on && crates);
    await view.render(page(true));
    await view.draw();
    assert.ok(view.state.scene.getObjectByName('crate'));
    await view.render(page(false));
    await view.draw();
    assert.equal(view.state.scene.getObjectByName('crate'), undefined);
    await view.render(page(true));
    await view.draw();
    assert.ok(view.state.scene.getObjectByName('crate'));
    await assert.rejects(async () => {
        await view.render(h(Simulation, { game: m.game }, crates, h(Entities, { of: Crate }, () => null)));
        await view.draw();
    }, error => (error.errors ?? [error]).every(({ message }) => /two <Entities> for Crate/.test(message)));
});

await test("what stops the match is thrown where an error boundary catches it", async () => {
    const m = match('r3f-errors');
    let caught = null;
    class Boundary extends React.Component {
        state = { failed: false };
        static getDerivedStateFromError() { return { failed: true }; }
        componentDidCatch(error) { caught = error; }
        render() { return this.state.failed ? null : this.props.children; }
    }
    const said = console.error;
    console.error = () => {}; // React says each error it caught
    try {
        ThreeSimulation.load = async () => { throw new Error('no program'); };
        let view = await canvas();
        await view.render(h(Boundary, null, h(Simulation, { game: m.game })));
        assert.match(caught?.message ?? '', /no program/);
        await view.unmount();
        const loads = loading(m);
        view = await canvas();
        await view.render(h(Boundary, null, h(Simulation, { game: m.game })));
        m.page.host.frame = () => { throw new Error('the program stopped'); };
        await view.draw();
        assert.match(caught.message, /the program stopped/);
        assert.equal(loads.open, 0);
        await view.unmount();
    } finally {
        console.error = said;
    }
});

await test("the match's animator poses bones that React adds, as a character finishes loading", async () => {
    const game = { name: 'r3f-bones', typesHash: 'r3f-bones', runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
    const list = (name, element, offset) => ({ name, type: 'List', kind: 'list', dim: 1, ref: -1, offset, size: 4, element, is: listOf(name === 'pose' ? sized('Bone', 40) : text) });
    const schema = { typesHash: game.typesHash, enums: [], types: [TRANSFORM_TYPE,
        { name: 'Animator.Animated', kind: 'component', size: 0, fields: [], local: 2 },
        { name: 'Animator.Animated.local', kind: 'component', size: 8, fields: [list('pose', 40, 0), list('boneNames', 8, 4)] }] };
    const embed = new MockEmbed({ schema, writeScene(w) {
        w.writeEntities(1, null);
        w.writeComponent(0, 40, [0], (v, at) => [0, 0, 0, 0, 0, 0, 1, 1, 1, 1].forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
        w.writeComponent(1, 0, [0], () => {});
        const lists = [new Float32Array([5, 0, 0, 0, 0, 0, 1, 1, 1, 1]), new Uint32Array([w.internString('Hips'), 0])]
            .map(list => w.internBytes(new Uint8Array(list.buffer)));
        w.writeComponent(2, 8, [0], (v, at) => lists.forEach((n, i) => v.setUint32(at + i * 4, n, true)), { local: true });
    } });
    loading({ game, schema, page: embed.page() });
    let loaded;
    const Character = () => {
        const [ready, setReady] = React.useState(false);
        loaded = () => setReady(true);
        return ready && h('bone', { name: 'Hips' });
    };
    const view = await canvas(), Animated = { kind: 'component', name: 'Animator.Animated', game };
    await view.render(h(Simulation, { game }, h(Entities, { of: Animated }, () => h(Character))));
    for (let i = 0; i < 3; i++) await view.draw();
    await act(async () => loaded());
    for (let i = 0; i < 10; i++) await view.draw(); // It looks for them again every ten frames
    assert.equal(view.state.scene.getObjectByName('Hips').position.x, 5);
    await view.unmount();
});

await test("a click on an entity's mesh reaches its onClick", async () => {
    const { events } = await import('@react-three/fiber');
    const m = match('r3f-click');
    loading(m);
    let clicked = 0;
    const view = await canvas({ events, camera: { position: [-4, 5, 10] } });
    await view.render(h(Simulation, { game: m.game }, h(Entities, { of: m.component('Crate') }, () =>
        h('mesh', { onPointerDown: () => clicked++ }, h('boxGeometry'), h('meshBasicMaterial')))));
    await view.draw();
    view.state.camera.lookAt(-4, 5, 0);
    view.state.scene.updateMatrixWorld(true);
    view.state.camera.updateMatrixWorld(true);
    const at = (offsetX, offsetY) => view.state.events.handlers.onPointerDown({ offsetX, offsetY, pointerId: 1, target: {}, type: 'pointerdown' });
    at(10, 10);
    assert.equal(clicked, 0);
    at(400, 300);
    assert.equal(clicked, 1);
    await view.unmount();
});

if (!process.exitCode) console.log(`r3f: ${passes()} passed`);
process.exit();
