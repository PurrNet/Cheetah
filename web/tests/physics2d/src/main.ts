// C09_physics_2d conformance page (web/tests/physics2d.mjs): loads the Box2D simulation with Three.js,
// steps >= 120 ticks, and verifies tilemaps, polygons, kinematics parity, touch/part events & sensor inside(),
// raycast/raycastAll/overlap/overlapPoint queries, distance & revolute joints, layers/masks, and Three.js Object3D sync.
import { BoxGeometry, CircleGeometry, Mesh, MeshBasicMaterial, Scene } from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import {
    Arm,
    Ball,
    Coin,
    Crate,
    Ghost,
    Hatch,
    Pit,
    Lander,
    Ledge,
    Marble,
    Mover,
    Pendulum,
    Physics2DWorld,
    SensorZone,
    Shuttle,
    Trapdoor,
    Wedge,
    shown,
} from "./world.js";

const post = (path: string, body: string) => fetch(path, { method: "POST", body });
const log = (line: string) => post("/log", line);
let over = false;
async function end(code: number, line: string) {
    if (over) return;
    over = true;
    await log(line);
    await post("/result", String(code));
}

function check(what: string, ok: boolean, detail = "") {
    if (!ok) throw new Error(`${what}${detail ? `: ${detail}` : ""}`);
    void log(`ok: ${what}`);
}

const scene = new Scene();
const sim = await Simulation.load(game, { scene, start: true });

const mat = new MeshBasicMaterial({ color: 0x3b82f6 });
sim.models(Crate, () => new Mesh(new BoxGeometry(1, 1, 0.2), mat));
sim.models(Ball, () => new Mesh(new CircleGeometry(0.4, 16), mat));
sim.models(Wedge, () => new Mesh(new BoxGeometry(1, 1, 0.2), mat));
sim.models(Arm, () => new Mesh(new BoxGeometry(1.5, 0.3, 0.2), mat));
sim.models(Mover, () => new Mesh(new BoxGeometry(1, 0.5, 0.2), mat));
sim.models(Lander, () => new Mesh(new BoxGeometry(1, 1, 0.2), mat));

async function frames(what: string, until: () => boolean, most = 1200) {
    for (let i = 0; i < most; i++) {
        sim.frame();
        if (until()) return;
        await new Promise(next => requestAnimationFrame(next));
    }
    throw new Error(`${what}: not in ${most} frames (ticks=${Physics2DWorld.ticks})`);
}

try {
    await frames("physics stepped >= 120 ticks", () => (Physics2DWorld.ticks ?? 0) >= 120);

    // 1. Tilemap & 2D bodies
    const crate = sim.entities(Crate)[0]!;
    const ball = sim.entities(Ball)[0]!;
    const wedge = sim.entities(Wedge)[0]!;
    const mover = sim.entities(Mover)[0]!;
    const sensor = sim.entities(SensorZone)[0]!;
    const pendulum = sim.entities(Pendulum)[0]!;
    const arm = sim.entities(Arm)[0]!;
    const ghost = sim.entities(Ghost)[0]!;
    const lander = sim.entities(Lander)[0]!;

    check("Crate settled on solid tilemap row 1 (y ~ 0.5)",
        Math.abs(crate.body.position.y - 0.5) < 0.08 && Math.abs(crate.body.position.x - -2) < 0.08,
        `pos=(${crate.body.position.x.toFixed(3)}, ${crate.body.position.y.toFixed(3)})`);
    check("Crate localized instance @simulate ran >= 120 ticks",
        crate.state.ticks >= 120, `ticks=${crate.state.ticks}`);

    check("Ball fell into 2-tile pit and settled on row 0 top (y ~ -0.6)",
        ball.body.position.y < -0.4 && Math.abs(ball.body.position.y - -0.6) < 0.08 && Math.abs(ball.body.position.x) < 0.1,
        `pos=(${ball.body.position.x.toFixed(3)}, ${ball.body.position.y.toFixed(3)})`);

    // 2. Polygons
    check("Wedge polygon settled cleanly on row 1 (y ~ 0.5)",
        Math.abs(wedge.body.position.y - 0.5) < 0.08 && Math.abs(wedge.body.position.x - 2.5) < 0.08,
        `pos=(${wedge.body.position.x.toFixed(3)}, ${wedge.body.position.y.toFixed(3)})`);

    // 3. Expected kinematics parity (N = 60 ticks, t = 1.0s, g = -10)
    const expectedFreeFallY = 20 + 0.5 * -10 * 1.0 * 1.0; // 15.0
    check("FreeFaller matches kinematics y = 20 + 0.5*g*t^2 within 0.25 at 60 ticks",
        Math.abs(Physics2DWorld.freeFallYAt60 - expectedFreeFallY) < 0.25,
        `y=${Physics2DWorld.freeFallYAt60.toFixed(4)} vs expected=${expectedFreeFallY}`);

    const expectedMoverX = 10 + 3 * 1.0; // 13.0
    check("Kinematic Mover matches x = 10 + v*t within 0.1 at 60 ticks",
        Math.abs(Physics2DWorld.moverXAt60 - expectedMoverX) < 0.1,
        `x=${Physics2DWorld.moverXAt60.toFixed(4)} vs expected=${expectedMoverX}`);

    // 4. Solid & sensor touch/part events + inside()
    check("Solid Touched & Parted fired on bouncing Ball instance handlers",
        ball.state.solidTouches >= 1 && ball.state.solidParts >= 1,
        `touches=${ball.state.solidTouches}, parts=${ball.state.solidParts}`);
    check("Solid Touched fired on Crate, Wedge, Lander instance handlers",
        crate.state.solidTouches >= 1 && wedge.state.solidTouches >= 1 && lander.state.solidTouches >= 1,
        `crate=${crate.state.solidTouches}, wedge=${wedge.state.solidTouches}, lander=${lander.state.solidTouches}`);
    check("Sensor Touched, Parted, and Physics2D.inside() fired on SensorZone",
        sensor.state.entered >= 1 && sensor.state.exited >= 1 && sensor.state.maxInside >= 1 && sensor.state.lastInside === 0,
        `entered=${sensor.state.entered}, exited=${sensor.state.exited}, maxInside=${sensor.state.maxInside}, lastInside=${sensor.state.lastInside}`);
    check("External static @on(Touched/Parted) ECS handlers heard solid and sensor events",
        Physics2DWorld.globalSolidTouches >= 4 && Physics2DWorld.globalSolidParts >= 1
            && Physics2DWorld.globalSensorTouches >= 1 && Physics2DWorld.globalSensorParts >= 1,
        `solid=(${Physics2DWorld.globalSolidTouches}/${Physics2DWorld.globalSolidParts}), sensor=(${Physics2DWorld.globalSensorTouches}/${Physics2DWorld.globalSensorParts})`);

    // 5. Queries
    check("Queries ran after physics settle", Physics2DWorld.queriesRan === 1, `ran=${Physics2DWorld.queriesRan}`);
    check("Physics2D.raycast hit resting Crate top (y ~ 1.0, normal.y > 0.9)",
        Physics2DWorld.rayHitOk === 1 && Math.abs(Physics2DWorld.rayHitY - 1.0) < 0.08 && Physics2DWorld.rayHitNormalY > 0.9,
        `ok=${Physics2DWorld.rayHitOk}, y=${Physics2DWorld.rayHitY.toFixed(3)}, ny=${Physics2DWorld.rayHitNormalY.toFixed(3)}`);
    check("Physics2D.raycastAll returned >= 2 hits across bodies",
        Physics2DWorld.rayAllCount >= 2, `count=${Physics2DWorld.rayAllCount}`);
    check("Physics2D.overlap found bodies around Crate",
        Physics2DWorld.overlapCount >= 2, `count=${Physics2DWorld.overlapCount}`);
    check("Physics2D.overlapPoint found Crate and missed empty space",
        Physics2DWorld.overlapPointCount >= 1 && Physics2DWorld.overlapEmptyCount === 0,
        `atCrate=${Physics2DWorld.overlapPointCount}, atEmpty=${Physics2DWorld.overlapEmptyCount}`);

    // 6. Joints
    const pdx = pendulum.body.position.x - -8;
    const pdy = pendulum.body.position.y - 6;
    const pDist = Math.hypot(pdx, pdy);
    check("DistanceJoint pendulum swung downward while preserving length 2.0 (±0.15)",
        pendulum.body.position.y < 6 && pendulum.state.minY < 5.0
            && Math.abs(pDist - 2.0) < 0.15 && pendulum.state.maxDistErr < 0.15,
        `pos=(${pendulum.body.position.x.toFixed(3)}, ${pendulum.body.position.y.toFixed(3)}), dist=${pDist.toFixed(3)}, minY=${pendulum.state.minY.toFixed(3)}, maxErr=${pendulum.state.maxDistErr.toFixed(3)}`);

    check("HingeJoint motorized Arm spun cleanly (|angle| > 0.5)",
        Math.abs(arm.body.angle) > 0.5 && arm.state.maxAbsAngle > 1.0,
        `angle=${arm.body.angle.toFixed(3)}, maxAbsAngle=${arm.state.maxAbsAngle.toFixed(3)}`);

    // 7. Collision layers & filtered raycasts
    check("Ghost (layer 2, mask 2) fell straight through TileFloor (y < -3)",
        ghost.body.position.y < -3, `y=${ghost.body.position.y.toFixed(3)}`);
    check("Lander (layer 4, mask 1) landed on TileFloor (y ~ 0.5)",
        Math.abs(lander.body.position.y - 0.5) < 0.08 && Math.abs(lander.body.position.x - -3.5) < 0.08,
        `pos=(${lander.body.position.x.toFixed(3)}, ${lander.body.position.y.toFixed(3)})`);
    check("Filtered raycast at Lander: mask 2 missed, mask 4 hit top (y ~ 1.0)",
        Physics2DWorld.filteredMissOk === 1 && Physics2DWorld.filteredHitOk === 1
            && Math.abs(Physics2DWorld.filteredHitY - 1.0) < 0.08,
        `missOk=${Physics2DWorld.filteredMissOk}, hitOk=${Physics2DWorld.filteredHitOk}, hitY=${Physics2DWorld.filteredHitY.toFixed(3)}`);

    // A collider's `enabled`, and a body's layer, set as the game runs
    const trapdoor = sim.entities(Trapdoor)[0]!;
    const marbles = [...sim.entities(Marble)].sort((a, b) => a.state.lane - b.state.lane).map(m => m.body.position.y);
    check("a panel turned off drops its marble, the other holds its own, and it's on again",
        marbles[0]! < 5 && Math.abs(marbles[1]! - 6.75) < 0.08 && trapdoor.left.enabled && trapdoor.right.enabled,
        `y=${marbles}, left=${trapdoor.left.enabled}, right=${trapdoor.right.enabled}`);
    check("a body's layer set as the game runs is each of its colliders'",
        marbles[2]! < 5 && marbles[3]! < 5, `y=${marbles}`);
    const ledge = sim.entities(Ledge)[0]!;
    check("a collider made narrower drops what stood on its edge alone, one moved lets down what stood on it, and the page reads both",
        Math.abs(marbles[7]! - 6.75) < 0.08 && marbles[8]! < 5 && Math.abs(marbles[9]! - 5.75) < 0.08 && ledge.top.size.x === 1 && ledge.step.offset.y === -1,
        `y=${marbles}, top=${ledge.top.size.x}, step=${ledge.step.offset.y}`);
    const hatch = sim.entities(Hatch)[0]!;
    check("a tilemap turned off drops what stands on each of its pieces, and not what is on another box, and it's on again",
        marbles[4]! < 5 && marbles[5]! < 5 && Math.abs(marbles[6]! - 6.75) < 0.08 && hatch.state.wasOff && hatch.tiles.enabled,
        `y=${marbles}, wasOff=${hatch.state.wasOff}, tiles=${hatch.tiles.enabled}`);
    const pit = sim.entities(Pit)[0]!, cells = [0, 1, 1.5, 18, 19, 20, -1].map(col => pit.ground.isSolid(col, 0) ? 1 : 0).join("");
    check("a tile dug drops what stands on it alone, one built holds what lands on it, and the page and a view read both",
        marbles[10]! < 5 && Math.abs(marbles[11]! - 7) < 0.08 && Math.abs(marbles[12]! - 7) < 0.08 && cells === "1001000" && pit.ground.columns === 20
        && pit.ground === pit.ground && shown.pit === "1010true", `y=${marbles.slice(10)}, cells=${cells}, drawn=${shown.pit}`);
    const coin = sim.entities(Coin)[0]!.state;
    check("a body spins no faster than the world has them", Math.abs(coin.spin - 20) < 0.01, `spin=${coin.spin}`);

    const [own, given] = sim.entities(Shuttle).map(s => s.state);
    check("a constructor places a 2D body where the spawn gives no place, and a helper moves the body it's handed",
        own!.started.x === 40 && own!.started.y === 9 && given!.started.x === 60 && given!.started.y === 1 && own!.fastest === 3
        && Math.abs(own!.left - 42.95) < 0.02 && own!.position.x === 50 && own!.position.y === 3 && own!.position.z === 0,
        `started=${own!.started.x},${own!.started.y} ${given!.started.x},${given!.started.y}, left=${own!.left}, fastest=${own!.fastest}, at=${own!.position.x},${own!.position.y},${own!.position.z}`);
    const shuttle = sim.entities(Shuttle)[0]!;
    check("a Quat turns a 2D body about z, and reading it gives its angle back",
        Math.abs(shuttle.body.angle - (4 - 2 * Math.PI)) < 1e-4 && Math.abs(Math.abs(own!.turned.z) - Math.sin(2)) < 1e-4 && own!.turned.x === 0 && own!.turned.y === 0,
        `angle=${shuttle.body.angle}, turned=${own!.turned.x},${own!.turned.y},${own!.turned.z},${own!.turned.w}`);

    // 8. Three.js Object3D syncing (x, y, 0) and rotation.z from Box2D.Body
    const crateModel = sim.modelOf(crate)!;
    const ballModel = sim.modelOf(ball)!;
    const wedgeModel = sim.modelOf(wedge)!;
    const armModel = sim.modelOf(arm)!;
    const moverModel = sim.modelOf(mover)!;
    const landerModel = sim.modelOf(lander)!;
    check("All registered 2D entity models exist in Three.js scene",
        !!crateModel && !!ballModel && !!wedgeModel && !!armModel && !!moverModel && !!landerModel
            && crateModel.parent === scene && armModel.parent === scene);
    check("Crate Three.js Object3D synced (x, y, 0) from Box2D.Body",
        Math.abs(crateModel.position.x - crate.body.position.x) < 0.05
            && Math.abs(crateModel.position.y - crate.body.position.y) < 0.05
            && crateModel.position.z === 0,
        `model=(${crateModel.position.x.toFixed(3)}, ${crateModel.position.y.toFixed(3)}, ${crateModel.position.z}), body=(${crate.body.position.x.toFixed(3)}, ${crate.body.position.y.toFixed(3)})`);
    check("Ball Three.js Object3D synced (x, y, 0) into pit from Box2D.Body",
        Math.abs(ballModel.position.x - ball.body.position.x) < 0.05
            && Math.abs(ballModel.position.y - ball.body.position.y) < 0.05
            && ballModel.position.z === 0,
        `model=(${ballModel.position.x.toFixed(3)}, ${ballModel.position.y.toFixed(3)}, ${ballModel.position.z})`);
    check("Mover Three.js Object3D synced kinematic position from Box2D.Body",
        Math.abs(moverModel.position.x - mover.body.position.x) < 0.2
            && Math.abs(moverModel.position.y - 4) < 0.05
            && moverModel.position.z === 0,
        `model=(${moverModel.position.x.toFixed(3)}, ${moverModel.position.y.toFixed(3)}, ${moverModel.position.z}), body=(${mover.body.position.x.toFixed(3)}, ${mover.body.position.y.toFixed(3)})`);
    const sinDiff = Math.abs(Math.sin(armModel.rotation.z) - Math.sin(arm.body.angle));
    const cosDiff = Math.abs(Math.cos(armModel.rotation.z) - Math.cos(arm.body.angle));
    check("Arm Three.js Object3D synced position and rotation.z from Box2D.Body",
        Math.abs(armModel.position.x - 8) < 0.05 && Math.abs(armModel.position.y - 8) < 0.05
            && armModel.position.z === 0
            && Math.abs(armModel.rotation.z) > 0.3
            && sinDiff < 0.35 && cosDiff < 0.35,
        `rotZ=${armModel.rotation.z.toFixed(3)}, bodyAngle=${arm.body.angle.toFixed(3)}, sinDiff=${sinDiff.toFixed(3)}, cosDiff=${cosDiff.toFixed(3)}`);

    sim.close();
    await end(0, "passed");
} catch (e) {
    sim.close();
    await end(1, `FAILED: ${(e as Error).stack ?? e}`);
}
