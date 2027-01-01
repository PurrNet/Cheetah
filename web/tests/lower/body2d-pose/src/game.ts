// `this.position` of an object with a 2D body is the body's place, as another's is and as the page reads it: (x, y, 0).
// Set, it sets the body's x and y.
// An object like this has no Transform, so a method that asked for one would never run.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, Vec3, type f32, type i32 } from "@purrnet/cheetah";

export class CrateState extends Simulated {
    at = Vec3.zero;
    height = 0;
    turns: i32 = 0;

    constructor(x: f32 = 0) {
        super();
        this.position = new Vec3(x, 0, 0);
    }

    @on(Physics2D.Touched) touched(e: Physics2D.Touched) {
        if (e.trigger) return;
        this.at = this.position;
    }

    @simulate rise(body: Physics2D.Body) {
        this.height = this.position.y - body.velocity.y;
    }

    @simulate wrap() {
        if (this.position.x > 10) this.position = new Vec3(-10, this.position.y, 0);
    }

    @simulate fall(body: Physics2D.Body) {
        this.position = this.position.add(new Vec3(0, -1, 0));
        body.velocity = Vec2.zero;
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

    // What the value is made of is worked out once, before the place is set
    @simulate pull() {
        for (const crate of CrateState.findAll()) crate.position = this.next(crate);
    }

    private next(crate: CrateState): Vec3 {
        crate.turns += 1;
        return crate.position.lerp(this.position, 0.5);
    }
}
