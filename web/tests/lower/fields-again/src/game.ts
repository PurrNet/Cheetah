// A field that a class above has and a class says again: one field, which starts as each class says in turn.
import { defineEntity, Events, local, on, Simulated, type i32 } from "@purrnet/cheetah";
import { Enemy as Foe, Sack } from "./enemy.js";

export class Rat extends Foe {
    hp: i32 = 3;
    speed = 4;
    names: string[] = ["rat"];
    stats = { hits: 1, reach: 2.5 };
    legs: i32 = 4;
    @local flash = 1;
    bites: i32 = this.hp + 1;
}

export class King extends Rat {
    hp = this.legs * 5; // (Worked out)
    declare target: Rat | null;
    constructor(public first: i32, public speed: number = 6) { super(first); }

    chase(): i32 { return this.target ? this.target.bites : 0; }
}

/** With no constructor above it, nor of its own. */
export class Box extends Simulated {
    hp: i32 = 5;
    name = "box";
}

export class Crate extends Box {
    size: i32 = 1;
    hp: i32 = 10;
}

export const Pile = defineEntity({ crate: Crate });

export class Den extends Simulated {
    sack = new Sack();

    @on(Events.Started) static open() { new Den(); }
    @on(Events.Spawned) begin() {
        const rat = Rat.spawn({ hp: 8, legs: 3 }), king = new King(2);
        king.target = rat;
        rat.hp += king.chase() + this.sack.size;
        Crate.spawn({ hp: 7 });
        Pile.spawn({});
    }
}
