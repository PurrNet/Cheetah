// `this.position` of an object with a 2D body is the body's place, as another's is and as the page reads it: (x, y, 0).
// An object like this has no Transform, so a method that asked for one would never run.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class CrateState extends Simulated {
    at = Vec3.zero;
    height = 0;

    @on(Physics2D.Touched) touched(e: Physics2D.Touched) {
        if (e.trigger) return;
        this.at = this.position;
    }

    @simulate rise(body: Physics2D.Body) {
        this.height = this.position.y - body.velocity.y;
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
    nearest = Vec3.zero;

    @simulate seek() {
        for (const crate of CrateState.findAll()) this.nearest = crate.position;
    }
}
