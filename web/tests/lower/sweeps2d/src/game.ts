// What a body would hit if it moved (Physics2D.sweep, sweepAll): a crate at rest on a floor, 4 meters from a wall on its
// right, behind a sensor, with a wall its mask leaves out on its left. compiler/tests/e2e/web_sweeps2d_run_test.c runs it
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, type i32 } from "@purrnet/cheetah";

export class CrateState extends Simulated {
    ahead = -1;
    wall = Vec2.zero;
    along = false;
    left = false;
    leftByMask = -1;
    sensor = -1;
    all: i32 = 0;
    started: i32 = 0;
    over = false;
    turned = -1;
    others = -1;

    @simulate look(body: Physics2D.Body) {
        const right = new Vec2(10, 0);
        const hit = Physics2D.sweep(this, right);
        if (hit !== null) {
            this.ahead = hit.fraction * 10;
            this.wall = hit.normal;
        }
        this.along = Physics2D.sweep(body, new Vec2(2, 0)) !== null;
        this.left = Physics2D.sweep(body, new Vec2(-10, 0)) !== null;
        const masked = Physics2D.sweep(body, new Vec2(-10, 0), { mask: 2 });
        if (masked !== null) this.leftByMask = masked.fraction * 10;
        const trigger = Physics2D.sweep(body, right, { includeSensors: true });
        if (trigger !== null) this.sensor = trigger.fraction * 10;
        this.all = Physics2D.sweepAll(this, right, { includeSensors: true }).length;
        this.started = Physics2D.sweepAll(this, right, { includeStart: true }).length;
        const above = new Vec2(0, 10);
        this.over = Physics2D.sweep(body, right, { from: above }) !== null;
        const spun = Physics2D.sweep(this, right, { from: new Vec2(0, 2), angle: Math.PI / 4 });
        if (spun !== null) this.turned = spun.fraction * 10;
        for (const lift of LiftState.findAll()) {
            const under = Physics2D.sweep(lift, new Vec2(0, -10));
            if (under !== null) this.others = under.fraction * 10;
        }
    }

    @on(Events.Started) static start() {
        Crate.spawn({ position: new Vec2(0, 0.5) });
        Lift.spawn({ position: new Vec2(0, 5) });
        Floor.spawn({ position: new Vec2(0, -0.5) });
        Wall.spawn({ position: new Vec2(5, 2) });
        Trigger.spawn({ position: new Vec2(3, 2) });
        Ghost.spawn({ position: new Vec2(-5, 2) });
    }
}

export class LiftState extends Simulated {
    number: i32 = 0;
}

export const Crate = defineEntity({ state: CrateState, body: new Physics2D.Body({ layer: 1, mask: 1 }), box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }) });
export const Lift = defineEntity({ state: LiftState, body: new Physics2D.Body({ type: "kinematic" }), box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }) });
export const Floor = defineEntity({ body: new Physics2D.Body({ type: "static" }), box: new Physics2D.BoxCollider({ size: new Vec2(40, 1) }) });
export const Wall = defineEntity({ body: new Physics2D.Body({ type: "static" }), box: new Physics2D.BoxCollider({ size: new Vec2(1, 4) }) });
export const Trigger = defineEntity({ body: new Physics2D.Body({ type: "static" }), box: new Physics2D.BoxCollider({ size: new Vec2(0.5, 4), trigger: true }) });
export const Ghost = defineEntity({ body: new Physics2D.Body({ type: "static", layer: 2 }), box: new Physics2D.BoxCollider({ size: new Vec2(1, 4) }) });
