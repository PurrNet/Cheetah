// `sim.instances` of @purrnet/babylon on a canvas, in headless Chrome (web/tests/run.mjs): what Babylon.js draws of it as a
// match changes (instances_cells.js), on WebGL, there also as the browser takes the GPU away, and on WebGPU, where the browser
// has it.
import { Camera } from '@babylonjs/core/Cameras/camera.js';
import { FreeCamera } from '@babylonjs/core/Cameras/freeCamera.js';
import { Engine } from '@babylonjs/core/Engines/engine.js';
import { WebGPUEngine } from '@babylonjs/core/Engines/webgpuEngine.js';
import '@babylonjs/core/Engines/WebGPU/Extensions/index.js';
import { StandardMaterial } from '@babylonjs/core/Materials/standardMaterial.js';
import { Color3, Color4 } from '@babylonjs/core/Maths/math.color.js';
import { Vector3 } from '@babylonjs/core/Maths/math.vector.js';
import { CreatePlane } from '@babylonjs/core/Meshes/Builders/planeBuilder.js';
import { Scene } from '@babylonjs/core/scene.js';
import { Simulation } from '@purrnet/babylon';
import { CELL, COLUMNS, done, drawn, ROWS, say } from '/tests/instances_cells.js';

async function drawnBy(name, engine, lose) {
    const canvas = engine.getRenderingCanvas(), scene = new Scene(engine);
    scene.useRightHandedSystem = true;
    scene.clearColor = new Color4(0, 0, 0, 1);
    const camera = new FreeCamera('camera', new Vector3(0, 0, 5), scene);
    camera.setTarget(Vector3.Zero());
    camera.mode = Camera.ORTHOGRAPHIC_CAMERA;
    [camera.orthoLeft, camera.orthoRight, camera.orthoTop, camera.orthoBottom] = [-0.5, COLUMNS - 0.5, 0.5, 0.5 - ROWS];
    const material = new StandardMaterial('white', scene);
    material.disableLighting = true;
    material.backFaceCulling = false;
    material.emissiveColor = Color3.White();
    material.allowShaderHotSwapping = false; // It would draw as before colors while it compiles for them
    const plane = CreatePlane('crate', { size: 1 }, scene);
    plane.material = material;
    let crates;
    await scene.whenReadyAsync();
    const draw = () => {
        engine.beginFrame();
        const before = engine._drawCalls.current;
        scene.render();
        const calls = engine._drawCalls.current - before;
        engine.endFrame();
        return calls;
    };
    // A draw of what isn't compiled yet only asks for it
    const ready = async () => {
        for (let i = 0; i < 300 && !draw(); i++) await new Promise(after => setTimeout(after, 10));
    };
    await drawn(name, canvas, {
        make: (game, page, schema) => Simulation.create(game, page, schema, { scene }),
        crates: (sim, component) => { crates = sim.instances(component, plane); },
        draw, ready,
        color: (i, red) => {
            if (!crates.isVerticesDataPresent('instanceColor')) crates.thinInstanceRegisterAttribute('color', 4);
            crates.thinInstanceSetAttributeAt('color', i, red ? [1, 0, 0, 1] : [1, 1, 1, 1], false);
        },
        colored: () => crates.thinInstanceBufferUpdated('color'),
        lose: lose && (() => lose(engine)),
    });
    engine.dispose();
}

const canvas = () => Object.assign(document.createElement('canvas'), { width: COLUMNS * CELL, height: ROWS * CELL });

/** As a browser that runs out of GPU memory does, or a laptop that changes its GPU. */
async function taken(engine) {
    const back = new Promise(restored => engine.onContextRestoredObservable.addOnce(() => setTimeout(restored)));
    const context = engine._gl.getExtension('WEBGL_lose_context');
    context.loseContext();
    await new Promise(after => setTimeout(after, 50));
    context.restoreContext();
    await back;
}

try {
    await drawnBy('Babylon.js on WebGL', new Engine(canvas(), false), taken);
    if (await WebGPUEngine.IsSupportedAsync) {
        const engine = new WebGPUEngine(canvas(), { antialias: false });
        await engine.initAsync();
        await drawnBy('Babylon.js on WebGPU', engine);
    } else await say('Babylon.js on WebGPU: not drawn, this browser has none here');
    await done(0);
} catch (error) {
    await say(`FAILED: ${error && error.stack ? error.stack : error}`);
    await done(1);
}
