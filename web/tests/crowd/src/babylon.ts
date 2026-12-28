// The crowd's page drawn with Babylon.js.
import { FreeCamera } from "@babylonjs/core/Cameras/freeCamera.js";
import { Engine } from "@babylonjs/core/Engines/engine.js";
import { NullEngine } from "@babylonjs/core/Engines/nullEngine.js";
import { HemisphericLight } from "@babylonjs/core/Lights/hemisphericLight.js";
import { StandardMaterial } from "@babylonjs/core/Materials/standardMaterial.js";
import { Color3 } from "@babylonjs/core/Maths/math.color.js";
import { Quaternion, Vector3 } from "@babylonjs/core/Maths/math.vector.js";
import { CreateBox } from "@babylonjs/core/Meshes/Builders/boxBuilder.js";
import { Scene } from "@babylonjs/core/scene.js";
import { Simulation } from "@purrnet/babylon";
import { game } from "./game/game.js";
import { hashing, type Stage } from "./stage.js";

export function stage(canvas: HTMLCanvasElement, draws: boolean): Stage {
    const engine = draws ? new Engine(canvas, true) : new NullEngine();
    const scene = new Scene(engine);
    scene.useRightHandedSystem = true;
    new FreeCamera("camera", new Vector3(75, 60, 200), scene).setTarget(new Vector3(75, 0, 75));
    new HemisphericLight("light", Vector3.Up(), scene);
    const material = new StandardMaterial("blue", scene);
    material.diffuseColor = Color3.FromHexString("#4488cc");
    // Clones have one geometry, as Three.js's meshes have here
    const box = CreateBox("box", { width: 0.5, height: 1, depth: 0.5 }, scene);
    box.material = material;
    box.setEnabled(false);
    const model = () => {
        const mesh = box.clone("one");
        mesh.setEnabled(true);
        return mesh;
    };
    return {
        load: () => Simulation.load(game, { scene, canvas, start: true }),
        show(sim, kind, instanced) {
            if (instanced) (sim as Simulation).instances(kind, box);
            else (sim as Simulation).models(kind, model);
        },
        add() {
            const mesh = model(), turn = mesh.rotationQuaternion = Quaternion.Identity();
            return {
                place: (x, y, z) => { mesh.position.set(x, y, z); },
                turn: (x, y, z, w) => { turn.set(x, y, z, w); },
                resize: (x, y, z) => { mesh.scaling.set(x, y, z); },
                show: shown => { mesh.setEnabled(shown); },
                remove: () => { mesh.dispose(); },
            };
        },
        matrices: () => { for (const mesh of scene.meshes) mesh.computeWorldMatrix(); },
        draw: draws ? () => {
            engine.beginFrame();
            scene.render();
            engine.endFrame();
        } : null,
        hash() {
            const { add, said } = hashing();
            for (const mesh of scene.meshes) {
                if (!mesh.isEnabled()) continue;
                const { position: p, rotationQuaternion: q, scaling: s } = mesh;
                for (const x of [p.x, p.y, p.z, q?.x ?? 0, q?.y ?? 0, q?.z ?? 0, q?.w ?? 1, s.x, s.y, s.z]) add(x);
                for (const x of mesh.computeWorldMatrix(true).asArray()) add(x);
            }
            return said();
        },
    };
}
