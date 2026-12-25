// What breaks a joint: a force, none (0, and what isn't said), and one that's only known as the match runs
import { defineEntity, Events, on, Physics3D, Simulated, Vec3, type f32 } from "@purrnet/cheetah";

const NEVER = 0;

export class CrateState extends Simulated {
    holds: f32 = 0;

    @on(Events.Started)
    static setup() {
        const a = Crate.spawn({ position: new Vec3(0, 2, 0) });
        const b = Crate.spawn({ position: new Vec3(1, 2, 0) });
        Physics3D.fixedJoint(a, b, { breakForce: 50, breakTorque: 20 });
        Physics3D.fixedJoint(a, b, { breakForce: 0 });
        Physics3D.hingeJoint(a, b, { breakForce: NEVER, breakTorque: 20 });
        Physics3D.fixedJoint(a, b);
    }

    @on(Events.Destroyed)
    left() {
        const a = Crate.spawn({ position: new Vec3(0, 4, 0) });
        const b = Crate.spawn({ position: new Vec3(1, 4, 0) });
        Physics3D.distanceJoint(a, b, { length: 1, breakForce: this.holds });
    }
}

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics3D.Body({ mass: 2 }),
    collider: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});
