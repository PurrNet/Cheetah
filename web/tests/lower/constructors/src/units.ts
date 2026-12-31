// What makes an object of a simulated class: `new` and `spawn` run its constructor and the starts of its fields that are
// worked out, before any event of it. compiler/tests/e2e/web_constructors_run_test.c runs it. What JavaScript has of it too,
// the order above all, is compared with JavaScript itself: tests/same_answers/cases/typescript/constructors.txt
import { defineEntity, Events, on, onChanged, Physics3D, Simulated, Vec3, View, type f32, type i32, type PlayerID } from "@purrnet/cheetah";

export class Unit extends Simulated {
    hp: i32 = 10;
    most: i32 = this.hp * 2;
    began: i32 = 0;
    beganAt = Vec3.zero;
    changes: i32 = 0;

    constructor(public speed: f32, by: i32 = 1) {
        super();
        this.hp += by;
        const shown = this.hp;
        View(() => console.log(`a unit of ${shown}`));
    }

    /** Everything the constructor and the spawn gave it is there as it begins. */
    @on(Events.EarlySpawned) begin() {
        this.began = this.hp;
        this.beganAt = this.position;
    }
    /** Not for what it's made with: only for what changes after. */
    @onChanged("hp") hurt() { this.changes++; }
}

export class Elite extends Unit {
    rank: i32 = this.most + 1;
    lead: Unit | null = null;

    constructor(lead: Unit | null) {
        super(9, 5);
        this.lead = lead;
    }
}

/** Without a constructor of its own, it takes what the one above does. */
export class Scout extends Unit { seen: i32[] = [this.hp]; }

/** It puts itself somewhere, which a spawn's own place goes over. */
export class Flag extends Simulated {
    constructor(at: Vec3 = new Vec3(4, 0, 0), owner?: PlayerID) {
        super();
        this.position = at;
        if (owner !== undefined) this.giveOwnership(owner);
    }
}

/** Each of an entity's classes has a constructor, or starts that are worked out. */
export class Hull extends Simulated {
    size: i32;
    twice: i32;
    constructor(size: i32 = 6) {
        super();
        this.size = size;
        this.twice = size * 2;
    }
}
export class Engine extends Simulated {
    static least: i32 = 3;
    power: f32 = Math.max(2, Engine.least);
    kept: i32 = 2;
}
export class Bare extends Simulated { n: i32 = 5; }

export const Ship = defineEntity({
    hull: Hull,
    engine: Engine,
    bare: Bare,
    body: new Physics3D.Body({ mass: 10, gravityScale: 0 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});
