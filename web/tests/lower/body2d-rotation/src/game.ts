// `this.rotation` of an object with a 2D body is the body's angle as a Quat about z, and a Quat sets the angle: of this
// object, of another, and of one that may be of any class, which a plain class of the match may be handed.
import { defineEntity, Events, on, Physics2D, Quat, simulate, Simulated, Vec2, Vec3, type f32 } from "@purrnet/cheetah";

/** A plain class that is handed whom it's in. */
export class Trail {
    turn = Quat.identity;

    follow(owner: Simulated) {
        this.turn = owner.rotation;
    }
}

export class CrateState extends Simulated {
    turn = Quat.identity;
    heading: f32 = 0;
    trail = new Trail();

    constructor(heading: f32 = 0) {
        super();
        this.turnTo(heading);
    }

    private turnTo(heading: f32) {
        this.heading = heading;
        this.rotation = Quat.axisAngle(Vec3.forward, heading);
    }

    @simulate look() {
        this.turn = this.rotation;
        this.trail.follow(this);
    }

    @simulate spin(body: Physics2D.Body) {
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.forward, 0.1));
        body.spin = 0;
    }

    @on(Events.Started) static start() {
        Crate.spawn({ position: new Vec2(0, 3) });
        Magnet.spawn();
    }
}

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics2D.Body({}),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});

export class Magnet extends Simulated {
    turn = Quat.identity;
    last: Simulated | null = null;

    @simulate pull() {
        for (const crate of CrateState.findAll()) {
            this.turn = crate.rotation;
            crate.rotation = this.rotation;
            this.last = crate;
        }
        if (this.last && this.last.alive) this.last.rotation = this.last.rotation.mul(this.turn);
    }
}
