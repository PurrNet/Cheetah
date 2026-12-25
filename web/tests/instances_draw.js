// `sim.instances` of @purrnet/three on a canvas, in headless Chrome (web/tests/run.mjs): what Three.js's renderers draw of
// it as a match changes (instances_cells.js). WebGLRenderer, and WebGPURenderer on WebGPU, where the browser has it, and
// on WebGL. Each draws the crates, and then their shadows alone, which it keeps apart from the crates themselves. Run with
// the Three.js the packages are built with and with the oldest they're for (instances_draw_oldest.html).
import * as THREE from 'three';
import * as WEBGPU from 'three/webgpu'; // All of Three.js, which in its older versions is a copy with classes of its own
import { Simulation } from '@purrnet/three';
import { CELL, COLUMNS, done, drawn, ROWS, say } from '/tests/instances_cells.js';

async function drawnBy(name, three, options, Basic, Lambert) {
    const renderer = new (three.WebGPURenderer ?? three.WebGLRenderer)(options);
    const { Color, DirectionalLight, DoubleSide, Mesh, OrthographicCamera, PlaneGeometry, Scene } = three;
    renderer.setPixelRatio(1);
    renderer.setSize(COLUMNS * CELL, ROWS * CELL, false);
    if (renderer.init) await renderer.init();
    const scene = new Scene(), camera = new OrthographicCamera(-0.5, COLUMNS - 0.5, 0.5, 0.5 - ROWS, 0, 10);
    camera.position.z = 5;
    // How many calls it draws a scene in. WebGPURenderer names them another way, and has one of its own for the canvas
    const draw = of => {
        renderer.info.reset();
        renderer.render(of, camera);
        return renderer.info.render.drawCalls ?? renderer.info.render.calls;
    };
    const empty = draw(new Scene()), red = new Color(0xff0000), white = new Color(0xffffff);
    const make = (game, page, schema) => Simulation.create(game, page, schema, { scene });
    let crates;
    await drawn(name, renderer.domElement, {
        make, crates: (sim, component) => { crates = sim.instances(component, new PlaneGeometry(1, 1), new Basic()); },
        draw: () => draw(scene) - empty,
        color: (i, isRed) => crates.setColorAt(i, isRed ? red : white),
        colored: () => { crates.instanceColor.needsUpdate = true; },
    });

    // A white wall behind crates the camera doesn't see, and a light that shines straight at it
    const wall = new Mesh(new PlaneGeometry(COLUMNS, ROWS), new Lambert()), light = new DirectionalLight(0xffffff, Math.PI);
    const middle = [(COLUMNS - 1) / 2, (1 - ROWS) / 2], sees = light.shadow.camera;
    wall.position.set(...middle, -2);
    light.position.set(...middle, 5);
    light.target.position.set(...middle, 0);
    Object.assign(sees, { left: -COLUMNS / 2, right: COLUMNS / 2, bottom: -ROWS / 2, top: ROWS / 2 });
    wall.receiveShadow = light.castShadow = renderer.shadowMap.enabled = true;
    scene.add(wall, light, light.target);
    await drawn(`${name}, shadows`, renderer.domElement, {
        make, shadows: true,
        crates: (sim, component) => {
            crates = sim.instances(component, new PlaneGeometry(1, 1), new Basic({ colorWrite: false, depthWrite: false, side: DoubleSide }));
            crates.castShadow = true;
        },
        draw: () => draw(scene),
        // WebGPURenderer draws shadows once in a browser's frame, which its own callback begins
        ready: () => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))),
    });
    renderer.dispose();
}

try {
    await say(`Three.js 0.${THREE.REVISION}`);
    await drawnBy('WebGLRenderer', THREE, {}, THREE.MeshBasicMaterial, THREE.MeshLambertMaterial);
    const adapter = await navigator.gpu?.requestAdapter();
    if (adapter) await drawnBy('WebGPURenderer on WebGPU', WEBGPU, {}, WEBGPU.MeshBasicNodeMaterial, WEBGPU.MeshLambertNodeMaterial);
    else await say('WebGPURenderer on WebGPU: not drawn, this browser has none here');
    await drawnBy('WebGPURenderer on WebGL', WEBGPU, { forceWebGL: true }, WEBGPU.MeshBasicNodeMaterial, WEBGPU.MeshLambertNodeMaterial);
    await done(0);
} catch (error) {
    await say(`FAILED: ${error && error.stack ? error.stack : error}`);
    await done(1);
}
