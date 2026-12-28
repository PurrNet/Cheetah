// The crowd's page drawn with Three.js.
import * as THREE from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { hashing, type Stage } from "./stage.js";

export function stage(canvas: HTMLCanvasElement, draws: boolean): Stage {
    const scene = new THREE.Scene();
    const camera = new THREE.PerspectiveCamera(60, 1280 / 720, 0.1, 1000);
    camera.position.set(75, 60, 200);
    camera.lookAt(75, 0, 75);
    scene.add(new THREE.AmbientLight());
    const renderer = draws ? new THREE.WebGLRenderer({ canvas }) : null;
    const geometry = new THREE.BoxGeometry(0.5, 1, 0.5);
    const material = new THREE.MeshLambertMaterial({ color: 0x4488cc });
    const model = () => new THREE.Mesh(geometry, material);
    return {
        load: () => Simulation.load(game, { scene, canvas, start: true }),
        show(sim, kind, instanced) {
            if (instanced) (sim as Simulation).instances(kind, geometry, material);
            else (sim as Simulation).models(kind, model);
        },
        add() {
            const mesh = model();
            scene.add(mesh);
            return {
                place: (x, y, z) => { mesh.position.set(x, y, z); },
                turn: (x, y, z, w) => { mesh.quaternion.set(x, y, z, w); },
                resize: (x, y, z) => { mesh.scale.set(x, y, z); },
                show: shown => { mesh.visible = shown; },
                remove: () => { scene.remove(mesh); },
            };
        },
        matrices: () => scene.updateMatrixWorld(),
        draw: renderer && (() => renderer.render(scene, camera)),
        hash() {
            const { add, said } = hashing();
            scene.updateMatrixWorld();
            for (const child of scene.children) {
                if (child === camera || (child as THREE.Light).isLight) continue;
                const { position: p, quaternion: q, scale: s } = child;
                for (const x of [p.x, p.y, p.z, q.x, q.y, q.z, q.w, s.x, s.y, s.z]) add(x);
                for (const x of child.matrixWorld.elements) add(x);
                add(child.visible ? 1 : 0);
            }
            return said();
        },
    };
}
