import { Simulated, Vec3, simulate, type PlayerID, type i32 } from "@purrnet/cheetah";

// A class's own member with the name of one that each simulated class has.
export class Rock extends Simulated {
    alive = true; // expect: PTS0006 includes: Simulated has an alive already. Rename Rock's.
    parent = 3; // expect: PTS0006 includes: Simulated has a parent already. Rename Rock's.
    position = new Vec3(1, 2, 3); // expect: PTS0006 includes: Simulated has a position already. Rename Rock's.
    hp: i32 = 3;
    destroy() { this.hp = 0; } // expect: PTS0006 includes: Simulated has a destroy already. Rename Rock's.
    send(x: number) { this.hp -= x; } // expect: PTS0006 includes: Simulated has a send already. Rename Rock's.
    @simulate update() { if (this.hp < 1) this.destroy(); }
}

// A getter and its setter are said once, and so is a class under another with the same one
export class Gun extends Simulated {
    n: i32 = 0;
    get owner(): PlayerID { return 1 as PlayerID; } // expect: PTS0006 includes: Simulated has an owner already. Rename Gun's.
    set owner(to: PlayerID) { this.n = 1; }
    static spawn(x: number) { return x; } // expect: PTS0006 includes: Simulated has a spawn already. Rename Gun's.
    @simulate update() { this.n += 1; }
}
export class BigRock extends Rock {
    destroy() { this.hp = 9; }
}

// One of its own constructor's
export class Ship extends Simulated {
    constructor(private alive: boolean) { super(); } // expect: PTS0006 includes: Simulated has an alive already. Rename Ship's.
    @simulate update() { if (this.alive) this.alive = false; }
}

// What the names are of elsewhere is its own: a plain class's, a method's variable
class Part { alive = true; destroy() { this.alive = false; } }
export class Car extends Simulated {
    part = new Part();
    @simulate update() { const alive = this.part.alive; if (alive) this.part.destroy(); }
}
