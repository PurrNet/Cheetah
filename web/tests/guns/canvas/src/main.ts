import { Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { Board, Bullet, Gun, Shot, Target } from "./gun.js";

const canvas = document.body.appendChild(document.createElement("canvas")), draw = canvas.getContext("2d")!;
canvas.width = 640;
canvas.height = 480;
const sim = await Simulation.load(game, { start: true });

/** What each frame showed of the bullets: how many there are, how many of them are whole, and how many are on their way. */
const frames: number[][] = [];
function frame() {
    sim.frame();
    draw.clearRect(0, 0, canvas.width, canvas.height);
    for (const { body } of sim.entities(Board)) draw.fillRect(body.position.x - 20, body.position.y - 30, 40, 60);
    const shots = sim.entities(Shot);
    for (const { body } of shots) draw.fillRect(body.position.x - 5, body.position.y - 5, 10, 10);
    frames.push([sim.entities(Bullet).length, shots.length, shots.filter((shot) => shot.body.velocity.x > 700).length]);
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);

Object.assign(window, {
    ticks: () => Gun.ticks,
    seen: () => ({
        fired: Gun.fired, landed: [...Gun.landed], frames,
        targets: sim.entities(Board).map(({ target, body }) => [target.lane, target.hp, body.position.x, body.position.y]),
        plain: sim.entities(Target).length,
    }),
});
