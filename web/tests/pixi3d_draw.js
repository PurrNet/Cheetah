// @purrnet/pixi3d on a canvas, in headless Chrome (web/tests/run.mjs): a character loaded from a glTF file, whose joint the
// match's animator moves, and PixiJS's own 2D over it, which takes the clicks on it. On WebGL, and on WebGPU where the browser
// has it.
import { Camera3D, Material3D, Mesh3D, Model3D, PlaneGeometry, View3D } from '@pixi/3d';
import { Application, Assets, Graphics } from 'pixi.js';
import { Simulation } from '@purrnet/pixi3d';
import { MockEmbed, TRANSFORM_TYPE, list as listOf, sized, text } from '/tests/mock_embed.mjs';

const say = line => fetch('/log', { method: 'POST', body: line });
const done = code => fetch('/result', { method: 'POST', body: String(code) });
const CELL = 40, WHITE = [255, 255, 255], RED = [255, 0, 0], GREEN = [0, 255, 0], NOTHING = [0, 0, 0]; // A unit of the match is 40 pixels

/** A square one wide, white, that only its joint `Arm` moves. `Arm` is in `Hips`. */
function character() {
    const floats = new Float32Array([
        -0.5, -0.5, 0, 0.5, -0.5, 0, 0.5, 0.5, 0, -0.5, 0.5, 0, // Where its corners are
        1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, // How much of a joint each has
        ...[0, 1].flatMap(() => [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1])]);
    const bytes = new Uint8Array([...new Uint8Array(floats.buffer), ...[0, 1, 2, 3].flatMap(() => [1, 0, 0, 0]), ...new Uint8Array(new Uint16Array([0, 1, 2, 0, 2, 3]).buffer)]);
    const views = [[0, 48], [48, 64], [112, 128], [240, 16], [256, 12]].map(([byteOffset, byteLength]) => ({ buffer: 0, byteOffset, byteLength }));
    const accessor = (bufferView, componentType, count, type, more) => ({ bufferView, componentType, count, type, ...more });
    return 'data:model/gltf+json;base64,' + btoa(JSON.stringify({
        asset: { version: '2.0' }, extensionsUsed: ['KHR_materials_unlit'], scene: 0, scenes: [{ nodes: [0] }],
        nodes: [{ name: 'Root', children: [1, 3] }, { name: 'Hips', children: [2] }, { name: 'Arm' }, { name: 'Body', mesh: 0, skin: 0 }],
        skins: [{ joints: [1, 2], inverseBindMatrices: 2 }],
        materials: [{ doubleSided: true, extensions: { KHR_materials_unlit: {} } }],
        meshes: [{ primitives: [{ attributes: { POSITION: 0, WEIGHTS_0: 1, JOINTS_0: 3 }, indices: 4, material: 0 }] }],
        accessors: [accessor(0, 5126, 4, 'VEC3', { min: [-0.5, -0.5, 0], max: [0.5, 0.5, 0] }), accessor(1, 5126, 4, 'VEC4'), accessor(2, 5126, 2, 'MAT4'),
            accessor(3, 5121, 4, 'VEC4'), accessor(4, 5123, 6, 'SCALAR')],
        bufferViews: views, buffers: [{ byteLength: bytes.length, uri: `data:application/octet-stream;base64,${btoa(String.fromCharCode(...bytes))}` }],
    }));
}

/** A match of one Animator.Animated at `state.place`, its Arm at `state.arm`. */
function animated(name, state) {
    const game = { name, typesHash: name, runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
    const list = (field, element, offset) => ({ name: field, type: 'List', kind: 'list', dim: 1, ref: -1, offset, size: 4, element, is: listOf(field === 'pose' ? sized('Bone', 40) : text) });
    const schema = { typesHash: name, enums: [], types: [TRANSFORM_TYPE,
        { name: 'Animator.Animated', kind: 'component', size: 0, fields: [], local: 2 },
        { name: 'Animator.Animated.local', kind: 'component', size: 8, fields: [list('pose', 40, 0), list('boneNames', 8, 4)] }] };
    const place = at => [...at, 0, 0, 0, 0, 1, 1, 1, 1];
    const embed = new MockEmbed({ schema, writeScene(w) {
        w.writeEntities(1);
        w.writeComponent(0, 40, [0], (v, at) => place(state.place).forEach((n, i) => v.setFloat32(at + i * 4, n, true)));
        w.writeComponent(1, 0, [0], () => {});
        const lists = [new Float32Array(place(state.arm)), new Uint32Array([w.internString('Arm'), 0])].map(of => w.internBytes(new Uint8Array(of.buffer)));
        w.writeComponent(2, 8, [0], (v, at) => lists.forEach((n, i) => v.setUint32(at + i * 4, n, true)), { local: true });
    } });
    return { game, schema, page: embed.page() };
}

async function drawnBy(preference) {
    const app = new Application();
    await app.init({ width: 8 * CELL, height: 6 * CELL, preference, background: '#000000', autoStart: false, preserveDrawingBuffer: true });
    document.body.append(app.canvas);
    const camera = new Camera3D({ mode: 'orthographic', orthographicSize: 4 }), view = app.stage.addChild(new View3D({ camera, autoResize: true }));
    camera.position.set(0, 0, 5);
    const state = { place: [1, 0], arm: [0, 0] }, { game, schema, page } = animated(`drawn by ${preference}`, state);
    const sim = Simulation.create(game, page, schema, { view, canvas: app.canvas });
    const source = await Assets.load(character());
    sim.models({ kind: 'component', name: 'Animator.Animated', game }, () => new Model3D(source));
    const ground = new Mesh3D({ geometry: new PlaneGeometry({ width: 8, height: 6 }), material: new Material3D({ baseColor: 0, alphaMode: 'opaque' }), eventMode: 'static' });
    ground.position.z = -1;
    view.root.addChild(ground);
    const clicks = [];
    ground.on('pointerdown', ({ hit3D }) => clicks.push(['ground', Math.round(hit3D.point.x), Math.round(hit3D.point.y)]));
    const button = app.stage.addChild(new Graphics().rect(0, 0, CELL, CELL).fill('#ff0000'));
    button.eventMode = 'static';
    button.on('pointerdown', () => clicks.push(['button']));

    const read = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
    read.canvas.width = app.canvas.width;
    read.canvas.height = app.canvas.height;
    const shows = (what, wanted) => {
        sim.frame();
        app.render();
        read.drawImage(app.canvas, 0, 0);
        for (const [x, y, want] of wanted) {
            const got = [...read.getImageData((x + 4) * CELL, (3 - y) * CELL, 1, 1).data.slice(0, 3)];
            if (want.some((n, i) => Math.abs(got[i] - n) > 2)) throw new Error(`${preference}, ${what}: at (${x}, ${y}) it is ${got}, not ${want}`);
        }
    };
    shows('the character where the match has it, and a button over the view', [[1, 0, WHITE], [1, 2, NOTHING], [-2, 0, NOTHING], [-3.5, 2.5, RED]]);
    state.arm = [0, 2];
    shows('its joint as the match has it', [[1, 2, WHITE], [1, 0, NOTHING], [-3.5, 2.5, RED]]);
    state.place = [-2, -1];
    shows('moved, with its joint', [[-2, 1, WHITE], [1, 2, NOTHING]]);

    const click = (x, y) => {
        const { left, top } = app.canvas.getBoundingClientRect();
        app.canvas.dispatchEvent(new PointerEvent('pointerdown', { clientX: left + (x + 4) * CELL, clientY: top + (3 - y) * CELL, button: 0, buttons: 1, bubbles: true, pointerType: 'mouse' }));
    };
    click(-3.5, 2.5);
    click(2, -2);
    if (JSON.stringify(clicks) !== '[["button"],["ground",2,-2]]') throw new Error(`${preference}: the clicks were ${JSON.stringify(clicks)}: one on the button is not the ground's too`);
    button.clear().rect(0, 0, CELL, CELL).fill('#00ff00');
    shows('the button as the page changes it', [[-3.5, 2.5, GREEN], [-2, 1, WHITE]]);
    const drawn = app.renderer.name;
    sim.close();
    app.destroy(true, { children: true });
    await say(`ok: a loaded character, its joint and a 2D button over the view, drawn by ${drawn}`);
}

try {
    await drawnBy('webgl');
    if (await navigator.gpu?.requestAdapter()) await drawnBy('webgpu');
    else await say('WebGPU: not drawn, this browser has none here');
    await done(0);
} catch (error) {
    await say(`FAILED: ${error && error.stack ? error.stack : error}`);
    await done(1);
}
