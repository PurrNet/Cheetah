import { Simulation } from "@purrnet/three";
import { BoxGeometry, Mesh, MeshBasicMaterial, PerspectiveCamera, Scene, SphereGeometry, WebGLRenderer } from "three";
import { Board, Shot } from "./entities.js";
import { game } from "./game/game.js";
import { Bullet, Gun, Target } from "./gun.js";

const scene = new Scene(), camera = new PerspectiveCamera(60, 4 / 3, 0.1, 100), renderer = new WebGLRenderer();
camera.position.set(5, 15, 12);
camera.lookAt(5, 0, 3);
renderer.setSize(640, 480);
document.body.append(renderer.domElement);
const sim = await Simulation.load(game, { scene, camera, start: true }), material = new MeshBasicMaterial({ color: 0xffb347 });
sim.models(Shot, () => new Mesh(new SphereGeometry(0.2), material));
sim.models(Board, () => new Mesh(new BoxGeometry(1, 1, 1), material));

/** What each frame showed of the bullets: how many there are, how many of them are whole, and how many are drawn on their way. */
const frames: number[][] = [];
renderer.setAnimationLoop(() => {
    sim.frame();
    const shots = sim.entities(Shot);
    frames.push([sim.entities(Bullet).length, shots.length, shots.filter((shot) => shot.body.velocity.x > 20 && shot.smoke.puffs < 3).length]);
    renderer.render(scene, camera);
});

Object.assign(window, {
    ticks: () => Gun.ticks,
    seen: () => ({
        fired: Gun.fired, landed: [...Gun.landed], frames,
        targets: sim.entities(Board).map(({ target, body }) => [target.lane, target.hp, body.position.x, body.position.z]),
        plain: sim.entities(Target).length,
    }),
});
