// A class on an entity with a 2D body and on one without: its position is its body's where it has one.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Tag extends Simulated { id: i32 = 0; }

export abstract class Marked extends Simulated {
    was = Vec3.zero;
    @simulate mark() { this.was = this.position; }
}
export class Stone extends Marked { weight: i32 = 1; }
export class Sign extends Marked { text = "here"; }

export class Finder extends Simulated {
    found = Vec3.zero;

    @simulate look() {
        for (const m of Marked.findAll()) this.found = m.position;
    }

    @on(Events.Started) static start() {
        Rock.spawn({ position: new Vec3(1, 0, 0) });
        Sign.spawn({ position: new Vec3(10, 0, 0) });
        Finder.spawn();
    }
}

export const Rock = defineEntity({ stone: Stone, body: new Physics2D.Body({ type: "static" }), box: new Physics2D.BoxCollider() });
