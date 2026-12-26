// What a body would hit if it moved (Physics3D.sweep, sweepAll): a crate at rest on a floor, 4 meters from a wall on its
// right, behind a sensor, with a wall its mask leaves out on its left. compiler/tests/e2e/web_sweeps_run_test.c runs it
import { defineEntity, Events, on, Physics3D, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class CrateState extends Simulated {
    ahead = -1;
    wall = Vec3.zero;
    along = false;
    left = false;
    leftByMask = -1;
    sensor = -1;
    all: i32 = 0;
    started: i32 = 0;
    over = false;
    turned = -1;
    others = -1;

    @simulate look(body: Physics3D.Body) {
        const right = new Vec3(10, 0, 0);
        const hit = Physics3D.sweep(this, right);
        if (hit !== null) {
            this.ahead = hit.fraction * 10;
            this.wall = hit.normal;
        }
        this.along = Physics3D.sweep(body, new Vec3(2, 0, 0)) !== null;
        this.left = Physics3D.sweep(body, new Vec3(-10, 0, 0)) !== null;
        const masked = Physics3D.sweep(body, new Vec3(-10, 0, 0), { mask: 2 });
        if (masked !== null) this.leftByMask = masked.fraction * 10;
        const trigger = Physics3D.sweep(body, right, { includeSensors: true });
        if (trigger !== null) this.sensor = trigger.fraction * 10;
        this.all = Physics3D.sweepAll(this, right, { includeSensors: true }).length;
        this.started = Physics3D.sweepAll(this, right, { includeStart: true }).length;
        const above = new Vec3(0, 10, 0);
        this.over = Physics3D.sweep(body, right, { from: above }) !== null;
        const spun = Physics3D.sweep(this, right, { from: new Vec3(0, 2, 0), rotation: Quat.axisAngle(Vec3.up, Math.PI / 4) });
        if (spun !== null) this.turned = spun.fraction * 10;
        for (const lift of LiftState.findAll()) {
            const under = Physics3D.sweep(lift, new Vec3(0, -10, 0));
            if (under !== null) this.others = under.fraction * 10;
        }
    }

    @on(Events.Started) static start() {
        Crate.spawn({ position: new Vec3(0, 0.5, 0) });
        Lift.spawn({ position: new Vec3(0, 5, 0) });
        Floor.spawn({ position: new Vec3(0, -0.5, 0) });
        Wall.spawn({ position: new Vec3(5, 2, 0) });
        Trigger.spawn({ position: new Vec3(3, 2, 0) });
        Ghost.spawn({ position: new Vec3(-5, 2, 0) });
    }
}

export class LiftState extends Simulated {
    number: i32 = 0;
}

export const Crate = defineEntity({ state: CrateState, body: new Physics3D.Body({ layer: 1, mask: 1 }), box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }) });
export const Lift = defineEntity({ state: LiftState, body: new Physics3D.Body({ type: "kinematic" }), box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }) });
export const Floor = defineEntity({ body: new Physics3D.Body({ type: "static" }), box: new Physics3D.BoxCollider({ size: new Vec3(40, 1, 40) }) });
export const Wall = defineEntity({ body: new Physics3D.Body({ type: "static" }), box: new Physics3D.BoxCollider({ size: new Vec3(1, 4, 4) }) });
export const Trigger = defineEntity({ body: new Physics3D.Body({ type: "static" }), box: new Physics3D.BoxCollider({ size: new Vec3(0.5, 4, 4), trigger: true }) });
export const Ghost = defineEntity({ body: new Physics3D.Body({ type: "static", layer: 2 }), box: new Physics3D.BoxCollider({ size: new Vec3(1, 4, 4) }) });
