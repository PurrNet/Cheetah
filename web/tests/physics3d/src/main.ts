// C08_physics_3d browser E2E test page (web/tests/physics3d.mjs):
// loads the Box3D simulation with Three.js models, steps >= 120 ticks, and asserts every 3D physics feature
// (dynamic/static/kinematic bodies, compound shapes, sensor/solid Touched/Parted + inside, raycasts/overlaps,
// distance/revolute joints, collision layers + filtered raycasts, and Three.js Object3D pose sync).
import { BoxGeometry, Mesh, MeshBasicMaterial, Scene, SphereGeometry } from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import {
    Crate, Door, Dumbbell, Floater, Ghost, Lander, Ledge, Marble, Mover, PendulumBob, PhysicsWorld, Probe, SensorZone, Sinker, Top, Trapdoor, seen,
} from "./world.js";

const post = (path: string, body: string) => fetch(path, { method: "POST", body });
const log = (line: string) => post("/log", line);

let over = false;
async function end(code: number, line: string) {
    if (over) return;
    over = true;
    await log(line).catch(() => {});
    await post("/result", String(code)).catch(() => {});
}

function check(what: string, ok: boolean, detail = "") {
    if (!ok) throw new Error(`${what}${detail ? `: ${detail}` : ""}`);
    void log(`ok: ${what}`);
}

const scene = new Scene();
const sim = await Simulation.load(game, { scene, start: true });

const boxGeo = new BoxGeometry(1, 1, 1);
const sphereGeo = new SphereGeometry(0.4);
const crateMat = new MeshBasicMaterial({ color: 0xd97706 });
const bobMat = new MeshBasicMaterial({ color: 0xef4444 });
const moverMat = new MeshBasicMaterial({ color: 0x3b82f6 });
const landerMat = new MeshBasicMaterial({ color: 0x10b981 });

sim.models(Crate, () => new Mesh(boxGeo, crateMat));
sim.models(PendulumBob, () => new Mesh(sphereGeo, bobMat));
sim.models(Mover, () => new Mesh(boxGeo, moverMat));
sim.models(Lander, () => new Mesh(boxGeo, landerMat));

async function stepUntil(what: string, until: () => boolean, maxMs = 20000) {
    const start = performance.now();
    while (performance.now() - start < maxMs) {
        sim.frame();
        if (until()) return;
        await new Promise<void>(next => {
            let done = false;
            const finish = () => { if (!done) { done = true; next(); } };
            requestAnimationFrame(finish);
            setTimeout(finish, 16);
        });
    }
    throw new Error(`${what}: timed out after ${maxMs}ms (ticks=${PhysicsWorld.ticks ?? 0})`);
}

function dist3(ax: number, ay: number, az: number, bx: number, by: number, bz: number): number {
    const dx = ax - bx, dy = ay - by, dz = az - bz;
    return Math.sqrt(dx * dx + dy * dy + dz * dz);
}

try {
    await stepUntil("all entities spawned", () =>
        sim.entities(Crate).length === 1
        && sim.entities(Mover).length === 1
        && sim.entities(Dumbbell).length === 1
        && sim.entities(SensorZone).length === 1
        && sim.entities(Probe).length === 1
        && sim.entities(PendulumBob).length === 1
        && sim.entities(Door).length === 1
        && sim.entities(Ghost).length === 1
        && sim.entities(Lander).length === 1,
    );

    await stepUntil("at least 120 physics ticks elapsed", () => (PhysicsWorld.ticks ?? 0) >= 120);

    const crate = sim.entities(Crate)[0]!;
    const mover = sim.entities(Mover)[0]!;
    const dumbbell = sim.entities(Dumbbell)[0]!;
    const sensor = sim.entities(SensorZone)[0]!;
    const probe = sim.entities(Probe)[0]!;
    const bob = sim.entities(PendulumBob)[0]!;
    const door = sim.entities(Door)[0]!;
    const ghost = sim.entities(Ghost)[0]!;
    const lander = sim.entities(Lander)[0]!;

    check("static Shown binds both the crate and its body once", seen.shown === 1, String(seen.shown));
    check("static views read physics with and without a script filter", seen.bodies > 120 && Math.abs(seen.crate - 0.5) < 0.08,
        JSON.stringify(seen));
    // 1. Dynamic, static & kinematic bodies
    check("dynamic Crate fell and settled on floor near y = 0.5",
        Math.abs(crate.position.y - 0.5) < 0.08 && Math.abs(crate.position.x) < 0.08,
        `pos=(${crate.position.x.toFixed(3)}, ${crate.position.y.toFixed(3)}, ${crate.position.z.toFixed(3)})`);
    check("localized CrateState @simulate and @on(Touched) ran",
        crate.state.ticks >= 120 && crate.state.solidTouched >= 1,
        `ticks=${crate.state.ticks}, solidTouched=${crate.state.solidTouched}`);
    check("kinematic Mover advanced smoothly along +X",
        mover.position.x > 2.5 && Math.abs(mover.position.y - 1.5) < 0.05 && Math.abs(mover.position.z - (-5)) < 0.05
        && mover.state.ticks >= 120,
        `pos=(${mover.position.x.toFixed(3)}, ${mover.position.y.toFixed(3)}, ${mover.position.z.toFixed(3)}), ticks=${mover.state.ticks}`);

    // 2. Compound shapes (Box3D.Part)
    check("compound Dumbbell settled upright on floor",
        Math.abs(dumbbell.position.y - 0.5) < 0.12 && dumbbell.state.ticks >= 120,
        `pos=(${dumbbell.position.x.toFixed(3)}, ${dumbbell.position.y.toFixed(3)}, ${dumbbell.position.z.toFixed(3)})`);
    check("raycast hits Dumbbell upper compound Part at y > 1.0",
        PhysicsWorld.dumbbellRayHit && PhysicsWorld.dumbbellRayY > 1.5 && PhysicsWorld.dumbbellRayNormalY > 0.9
        && PhysicsWorld.dumbbellRayPartDiffers,
        `hit=${PhysicsWorld.dumbbellRayHit}, y=${PhysicsWorld.dumbbellRayY?.toFixed(3)}, ny=${PhysicsWorld.dumbbellRayNormalY?.toFixed(3)}, partDiffers=${PhysicsWorld.dumbbellRayPartDiffers}`);

    // 3. Sensor + Solid Touched / Parted events & Physics3D.inside()
    check("trigger Touched and Parted events fired (e.trigger === true)",
        PhysicsWorld.sensorTouched >= 1 && PhysicsWorld.sensorParted >= 1
        && sensor.state.sensorTouched >= 1 && sensor.state.sensorParted >= 1
        && probe.state.sensorTouched >= 1 && probe.state.sensorParted >= 1,
        `world=(${PhysicsWorld.sensorTouched}/${PhysicsWorld.sensorParted}), sensor=(${sensor.state.sensorTouched}/${sensor.state.sensorParted}), probe=(${probe.state.sensorTouched}/${probe.state.sensorParted})`);
    check("solid Touched and Parted events fired (e.trigger === false)",
        PhysicsWorld.solidTouched >= 1 && PhysicsWorld.solidParted >= 1
        && probe.state.solidTouched >= 1 && probe.state.solidParted >= 1,
        `world=(${PhysicsWorld.solidTouched}/${PhysicsWorld.solidParted}), probe=(${probe.state.solidTouched}/${probe.state.solidParted})`);
    check("Physics3D.inside(sensor) detected Probe while inside sensor zone",
        PhysicsWorld.sensorMaxInside >= 1 && sensor.state.maxInside >= 1,
        `worldMax=${PhysicsWorld.sensorMaxInside}, sensorMax=${sensor.state.maxInside}`);

    // 4. Raycasts, ignore, raycastAll & overlap
    check("Physics3D.raycast hits resting Crate with point, normal.y > 0.9, and valid fraction",
        PhysicsWorld.crateRayHit
        && Math.abs(PhysicsWorld.crateRayY - 1.0) < 0.1
        && PhysicsWorld.crateRayNormalY > 0.9
        && PhysicsWorld.crateRayFraction > 0.4 && PhysicsWorld.crateRayFraction < 0.7,
        `hit=${PhysicsWorld.crateRayHit}, y=${PhysicsWorld.crateRayY?.toFixed(3)}, ny=${PhysicsWorld.crateRayNormalY?.toFixed(3)}, frac=${PhysicsWorld.crateRayFraction?.toFixed(3)}`);
    check("Physics3D.raycast with ignore skips Crate (both `ignore: crate` and `ignore: this`)",
        Math.abs(PhysicsWorld.crateRayIgnoreY) < 0.1
        && crate.state.ignoreSelfRayHit && Math.abs(crate.state.ignoreSelfRayY) < 0.1,
        `ignoreCrateY=${PhysicsWorld.crateRayIgnoreY?.toFixed(3)}, ignoreSelfY=${crate.state.ignoreSelfRayY?.toFixed(3)}`);
    check("Physics3D.raycastAll returns >= 2 hits through Crate + Floor",
        PhysicsWorld.raycastAllCount >= 2,
        `count=${PhysicsWorld.raycastAllCount}`);
    check("Physics3D.overlap finds Crate and Floor (>= 2 bodies)",
        PhysicsWorld.overlapCount >= 2,
        `count=${PhysicsWorld.overlapCount}`);

    // 5. Joints (distanceJoint & hingeJoint)
    const bobDist = dist3(bob.position.x, bob.position.y, bob.position.z, 8, 6, 0);
    check("distanceJoint pendulum swings under gravity (y < 6) while keeping distance 2.0 (±0.15)",
        bob.position.y < 5.95 && bob.state.minY < 5.0
        && Math.abs(bobDist - 2.0) < 0.15 && bob.state.maxDistError < 0.15,
        `pos=(${bob.position.x.toFixed(3)}, ${bob.position.y.toFixed(3)}, ${bob.position.z.toFixed(3)}), minY=${bob.state.minY.toFixed(3)}, dist=${bobDist.toFixed(3)}, maxErr=${bob.state.maxDistError.toFixed(3)}`);

    const doorDist = dist3(door.position.x, door.position.y, door.position.z, 14, 5, 0);
    check("hingeJoint door stays constrained near hinge anchor",
        doorDist < 1.1 && door.state.maxDistFromPost < 1.1 && door.position.y > 3.5,
        `pos=(${door.position.x.toFixed(3)}, ${door.position.y.toFixed(3)}, ${door.position.z.toFixed(3)}), dist=${doorDist.toFixed(3)}, maxDist=${door.state.maxDistFromPost.toFixed(3)}`);

    // 6. Collision layers & filtered raycasts
    check("Ghost (layer 2, mask 2) falls straight through Floor (layer 1, mask 5)",
        ghost.position.y < -1.0,
        `ghost.y=${ghost.position.y.toFixed(3)}`);
    check("Lander (layer 4, mask 1) lands on Floor near y = 0.5",
        Math.abs(lander.position.y - 0.5) < 0.08,
        `lander.pos=(${lander.position.x.toFixed(3)}, ${lander.position.y.toFixed(3)}, ${lander.position.z.toFixed(3)})`);
    check("filtered raycast with mask=2 misses Lander, mask=4 hits Lander",
        PhysicsWorld.filteredRayMissLayer2
        && PhysicsWorld.filteredRayHitLayer4
        && Math.abs(PhysicsWorld.filteredRayLayer4Y - 1.0) < 0.1
        && PhysicsWorld.filteredRayLayer4NormalY > 0.9,
        `miss2=${PhysicsWorld.filteredRayMissLayer2}, hit4=${PhysicsWorld.filteredRayHitLayer4}, y=${PhysicsWorld.filteredRayLayer4Y?.toFixed(3)}, ny=${PhysicsWorld.filteredRayLayer4NormalY?.toFixed(3)}`);

    // A collider's `enabled`, and a body's layer, set as the game runs
    const trapdoor = sim.entities(Trapdoor)[0]!;
    const marbles = [...sim.entities(Marble)].sort((a, b) => a.state.lane - b.state.lane).map(m => m.position.y);
    check("a panel turned off drops its marble, the other holds its own, and it's on again",
        marbles[0]! < 5 && Math.abs(marbles[1]! - 6.75) < 0.08 && trapdoor.left.enabled && trapdoor.right.enabled,
        `y=${marbles}, left=${trapdoor.left.enabled}, right=${trapdoor.right.enabled}`);
    check("a body's layer set as the game runs is each of its colliders'",
        marbles[2]! < 5 && marbles[3]! < 5, `y=${marbles}`);
    const ledge = sim.entities(Ledge)[0]!;
    check("a collider made narrower drops what stood on its edge alone, one moved lets down what stood on it, and the page reads both",
        Math.abs(marbles[4]! - 6.75) < 0.08 && marbles[5]! < 5 && Math.abs(marbles[6]! - 5.75) < 0.08 && ledge.top.size.x === 1 && ledge.step.offset.y === -1,
        `y=${marbles}, top=${ledge.top.size.x}, step=${ledge.step.offset.y}`);
    const sinker = sim.entities(Sinker)[0]!.state;
    check("a body's mask set as the game runs is each of its wheels', but one that has its own",
        sinker.stood && sinker.lost && sinker.held, `stood=${sinker.stood}, lost=${sinker.lost}, held=${sinker.held}`);
    const floater = sim.entities(Floater)[0]!;
    check("a force set on a body whose definition has no settings holds it up",
        Math.abs(floater.position.y - 4) < 0.1, `y=${floater.position.y}`);
    const tops = [...sim.entities(Top)].sort((a, b) => a.position.x - b.position.x).map(t => [t.state.spin, t.body.maxAngularVelocity] as const);
    check("a body spins no faster than its own limit, set as the game runs too, and one with none no faster than the world's",
        tops.length === 2 && Math.abs(tops[0]![0] - 3) < 0.01 && tops[0]![1] === 3 && Math.abs(tops[1]![0] - 20) < 0.01 && tops[1]![1] === -1,
        `spin, limit=${tops.join("; ")}`);

    // 7. Three.js Object3D model pose sync
    const checkModelSync = (name: string, entity: { readonly position: { x: number; y: number; z: number } }) => {
        const model = sim.modelOf(entity as never);
        check(`${name} has a Three.js model matching entity.position`,
            model !== undefined
            && dist3(model.position.x, model.position.y, model.position.z,
                entity.position.x, entity.position.y, entity.position.z) < 0.05,
            model
                ? `model=(${model.position.x.toFixed(3)},${model.position.y.toFixed(3)},${model.position.z.toFixed(3)}) vs entity=(${entity.position.x.toFixed(3)},${entity.position.y.toFixed(3)},${entity.position.z.toFixed(3)})`
                : "model is undefined");
    };
    checkModelSync("Crate", crate);
    checkModelSync("PendulumBob", bob);
    checkModelSync("Mover", mover);
    checkModelSync("Lander", lander);

    sim.close();
    await end(0, "passed");
} catch (e) {
    try { sim.close(); } catch { /* ignore */ }
    await end(1, `FAILED: ${(e as Error).stack ?? e}`);
}
