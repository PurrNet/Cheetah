// A class on an entity with a body, on one with another class and on one by itself: each object's place is its own, its
// body's where it has one. compiler/tests/e2e/web_body_on_some_run_test.c runs it
import { defineEntity, Events, on, Physics3D, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Tag extends Simulated { id: i32 = 0; }

export class Spin extends Simulated {
    turns: i32 = 0;
    was = Vec3.zero;

    @simulate go() {
        this.turns += 1;
        this.was = this.position;
        this.position = this.position.add(new Vec3(0, 1, 0));
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, 0.1));
    }
}

export class Finder extends Simulated {
    sum = Vec3.zero;

    @simulate look() {
        this.sum = Vec3.zero;
        for (const s of Spin.findAll()) this.sum = this.sum.add(s.position);
    }

    @on(Events.Started) static start() {
        Rock.spawn({ position: new Vec3(1, 0, 0) });
        Sign.spawn({ position: new Vec3(10, 0, 0) });
        Leaf.spawn({ position: new Vec3(100, 0, 0) });
        Finder.spawn();
    }
}

export const Rock = defineEntity({ spin: Spin, body: new Physics3D.Body({ type: "static" }), box: new Physics3D.BoxCollider() });
export const Sign = defineEntity({ spin: Spin, tag: Tag });
export const Leaf = defineEntity({ spin: Spin });
