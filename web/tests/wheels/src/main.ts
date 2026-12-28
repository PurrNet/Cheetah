// A car on Physics3D.WheelCollider in a page (web/tests/wheels.mjs): what the page reads of its wheels in plain code, in a
// @view and in a View(), where the model's wheels are, and what can't be done from the page.
import { Group, Mesh, Quaternion, Scene, Vector3 } from "three";
import { Physics3D, PurrError } from "@purrnet/cheetah";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { BRAKE, Car, DRIVE, Ground, Held, Racer, STAND, Walker, seen } from "./world.js";

const post = (path: string, body: string) => fetch(path, { method: "POST", body });
const log = (line: string) => post("/log", line);

let over = false;
async function end(code: number, line: string) {
    if (over) return;
    over = true;
    await log(line).catch(() => {});
    await post("/result", String(code)).catch(() => {});
}

function check(what: string, ok: boolean, detail: unknown = "") {
    if (!ok) throw new Error(`${what}: ${typeof detail === "string" ? detail : JSON.stringify(detail)}`);
    void log(`ok: ${what}`);
}
const near = (a: number, b: number, within: number) => Math.abs(a - b) <= within;

const scene = new Scene();
const sim = await Simulation.load(game, { scene, start: true });

// The car's model: two wheels straight under it, one turned about as a right-hand wheel often is, and one deeper in it
const NAMES = ["WheelFL", "WheelFR", "WheelRL", "WheelRR"] as const;
sim.models(Car, () => {
    const model = new Group(), axle = new Group();
    axle.position.set(0, 0.3, -1);
    axle.rotation.set(0.2, 0.5, 0);
    axle.scale.setScalar(0.5);
    for (const name of NAMES) {
        const wheel = new Mesh();
        wheel.name = name;
        if (name === "WheelFR") wheel.rotation.y = Math.PI;
        (name === "WheelRR" ? axle : model).add(wheel);
    }
    return model.add(axle);
});

async function stepUntil(what: string, until: () => boolean, each = () => {}, maxMs = 30000) {
    const start = performance.now();
    while (performance.now() - start < maxMs) {
        sim.frame();
        each();
        if (until()) return;
        await new Promise<void>(next => {
            let done = false;
            const finish = () => { if (!done) { done = true; next(); } };
            requestAnimationFrame(finish);
            setTimeout(finish, 4);
        });
    }
    throw new Error(`${what}: timed out after ${maxMs}ms`);
}

/** The error's code and message that `run` throws. */
function refused(run: () => void): string {
    try {
        run();
    } catch (error) {
        return error instanceof PurrError ? `${error.code} ${error.message}` : String(error);
    }
    return "nothing was refused";
}

try {
    await stepUntil("the car is there", () => sim.entities(Car).length === 1 && sim.entities(Held).length === 1);
    const car = sim.entities(Car)[0]!;
    const model = sim.modelOf(car)!;
    const at = new Vector3(), turn = new Quaternion(), about = new Quaternion(), rest = new Quaternion();
    const wheels = { WheelFL: car.frontLeft, WheelFR: car.frontRight, WheelRL: car.rearLeft, WheelRR: car.rearRight };

    // Each frame of the drive: the model's wheels are where worldPose() has them, and between two ticks they turn on
    let worst = 0, off = 0, between = 0, last = -1;
    const was = new Quaternion();
    await stepUntil("the car stands, drives, steers and stops", () => car.state.ticks > BRAKE + 5, () => {
        model.updateWorldMatrix(true, true);
        for (const name of NAMES) {
            const object = model.getObjectByName(name)!, pose = wheels[name].worldPose();
            worst = Math.max(worst, object.getWorldPosition(at).distanceTo(pose.position as unknown as Vector3));
            if (name === "WheelRR") continue; // Its holder turns it, which the mock's test has
            rest.setFromAxisAngle(new Vector3(0, 1, 0), name === "WheelFR" ? Math.PI : 0);
            about.set(pose.rotation.x, pose.rotation.y, pose.rotation.z, pose.rotation.w).multiply(rest);
            off = Math.max(off, object.getWorldQuaternion(turn).angleTo(about));
        }
        const now = model.getObjectByName("WheelRL")!.quaternion;
        if (car.state.ticks === last && last > STAND + 30 && last < DRIVE && now.angleTo(was) > 1e-4) between++;
        last = car.state.ticks;
        was.copy(now);
    });
    check("the model's wheels ride, steer and roll as the match's, every frame", worst < 1e-3 && off < 2e-3, { worst, off });
    check("...and are blended between two ticks", between > 0, { between });

    const s = car.state;
    const ground = sim.entities(Ground)[0]!;
    check("standing, the four wheels carry the car's weight, each its share", near(s.load, 1500 * 9.81, 1500 * 0.4) && near(s.up, 4, 1e-3) && near(s.sprung, 1500, 1),
        { load: s.load, up: s.up, sprung: s.sprung });
    check("driven by its rear wheels it goes ahead, and they roll faster than it goes by their slip", s.drove.z > 3 && near(s.drove.x, 0, 0.05)
        && s.forwardSlip > 0.02 && near(s.rpm * 2 * Math.PI * 0.35 / 60, s.speed * (1 + s.forwardSlip), s.speed * 0.05),
        { drove: s.drove, speed: s.speed, rpm: s.rpm, slip: s.forwardSlip });
    check("steered by 15 it turns to +x, which is a car's left as it looks along +z", s.steered.x > 0.3, s.steered);
    check("braked it stands", s.left < 0.05 && s.stopped.z > s.drove.z, { left: s.left, stopped: s.stopped });

    // Read in plain code, as the last frame has it
    const wheel = car.rearRight;
    check("a wheel is a Physics3D.WheelCollider, and the same object each time", wheel instanceof Physics3D.WheelCollider && car.rearRight === wheel);
    check("its members are the wheel's", near(wheel.radius, 0.35, 1e-6) && wheel.mass === 20 && near(wheel.center.x, -0.8, 1e-6) && near(wheel.suspensionDistance, 0.3, 1e-6)
        && wheel.suspensionSpring.spring === 35000 && wheel.suspensionSpring.damper === 4500 && wheel.suspensionSpring.targetPosition === 0.5
        && wheel.layer === 4 && wheel.mask === 3 && wheel.enabled && wheel.brakeTorque === 2000 && wheel.motorTorque === 0 && wheel.steerAngle === 0
        && wheel.mesh === "WheelRR" && car.rearLeft.sidewaysFriction.stiffness === 1.5 && near(car.rearLeft.sidewaysFriction.asymptoteValue, 0.75, 1e-6)
        && near(wheel.forwardFriction.extremumSlip, 0.4, 1e-6) && !wheel.suspensionExpansionLimited && near(wheel.wheelDampingRate, 0.25, 1e-6),
        Object.fromEntries(Object.entries(wheel)));
    check("...and those of a wheel nobody gave a layer are the body's", car.frontLeft.layer === 1 && car.frontLeft.mask === -1, [car.frontLeft.layer, car.frontLeft.mask]);
    const hit = car.frontLeft.groundHit()!;
    check("groundHit() is what the wheel stands on", car.frontLeft.isGrounded && hit !== null && near(hit.point.y, 0, 0.01) && near(hit.normal.y, 1, 1e-3)
        && hit.entity === (s.ground as unknown) && hit.part === hit.entity && near(hit.force, 1500 * 9.81 / 4, 800), hit && { ...hit, entity: 0, part: 0 });
    check("...with the sides the match has", near(hit.sidewaysDir.x, s.sideways.x, 0.01) && near(hit.sidewaysDir.z, s.sideways.z, 0.01), [hit.sidewaysDir, s.sideways]);
    check("the ground is the page's own object of it", ground.position.y === -0.5 && (hit.entity as unknown) === ground.state, String(hit.entity));
    const held = sim.entities(Held)[0]!;
    check("in the air it is null", held.wheel.groundHit() === null && !held.wheel.isGrounded && !held.state.hit);

    check("a @view asks for a wheel and a second collider by their names", seen.frames > 100 && seen.rpm > 50 && near(seen.roof, 0.4, 1e-6), seen);
    check("a View() has what its line read of the wheel", seen.shown === 1 && near(seen.slip, 1.5, 1e-6) && near(seen.hitY, 0, 0.01), seen);

    // The entity's other components, by the names TypeScript has of them
    check("a second collider is its own", near(car.roof.size.y, 0.4, 1e-6) && near(car.roof.offset.y, 0.45, 1e-6) && !car.roof.trigger && near(car.box.size.z, 4, 1e-6),
        [car.roof, car.box]);
    check("a body has its settings", car.body.type === "dynamic" && car.body.mass === 1500 && car.body.enabled && car.body.sleeping && !car.body.lockRotationX
        && car.body.force.y === 0 && car.body.layer === 1, car.body);
    const { controller } = sim.entities(Walker)[0]!;
    check("a CharacterController has its shape and where it stands", near(controller.radius, 0.4, 1e-6) && near(controller.height, 1.8, 1e-6) && controller.isGrounded, controller);

    // Driven by its pedals
    await stepUntil("the racer has gone backward", () => sim.entities(Racer)[0]!.state.ticks > BRAKE + 55);
    const racer = sim.entities(Racer)[0]!, r = racer.state;
    check("a Physics3D.Car goes ahead by its throttle, straight, no faster than its top speed", r.drove.z > -47 && near(r.drove.x, 50, 0.1) && r.speed > 7 && r.speed < 20.5,
        { drove: r.drove, speed: r.speed });
    check("steered above 0 it turns to +x, as a wheel's steerAngle does", r.angle > 5 && r.turned.x > 50.5, { angle: r.angle, turned: r.turned });
    check("braked it stands, and a throttle below 0 takes it backward", r.stopped < 0.05 && r.backward < -2, { stopped: r.stopped, backward: r.backward });
    check("the page reads its pedals, its settings and its speed", racer.car.throttle === -1 && racer.car.drive === "all" && racer.car.topSpeed === 20
        && racer.car.acceleration === 5 && racer.car.speed < -2 && racer.car.steer === 0 && !racer.car.handbrake, racer.car);

    // The match's: changed from the page by a command
    const no = refused(() => { (car.frontLeft as { radius: number }).radius = 1; });
    check("the page can't set one", no.includes("PWB0015") && no.includes("frontLeft.radius") && no.includes("@command"), no);
    check("...nor what the match alone does to it", refused(() => car.frontLeft.resetSprungMasses()).includes("PWB0015")
        && refused(() => car.frontLeft.configureVehicleSubsteps(5, 1, 1)).includes("PWB0015"), refused(() => car.frontLeft.resetSprungMasses()));
    s.flatten(0.25);
    await stepUntil("a command's wheel is changed", () => near(car.frontLeft.radius, 0.25, 1e-6));
    check("a command asks for a wheel the page leaves out", car.frontLeft.radius < 0.3);

    await log(`drove ${[s.load, s.sprung, s.speed, s.rpm, s.forwardSlip, s.drove.x, s.drove.y, s.drove.z, s.steered.x, s.steered.z, s.stopped.x, s.stopped.z, s.sideways.x].join(" ")}`);
    await end(0, "passed");
} catch (error) {
    await end(1, `FAILED: ${error instanceof Error ? error.stack ?? error.message : String(error)}`);
}
