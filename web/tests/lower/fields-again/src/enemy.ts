import { local, Simulated, type i32 } from "@purrnet/cheetah";

export abstract class Enemy extends Simulated {
    hp: i32 = 1;
    speed = 2;
    names = ["enemy"];
    stats = { hits: 0, reach: 1.5 };
    target: Enemy | null = null;
    first: i32;
    abstract legs: i32;
    @local flash = 0;

    constructor(more: i32 = 0) {
        super();
        this.first = this.hp + this.peek() + more; // The hp of an Enemy, whatever class this is
    }

    peek(): i32 { return this.hp; }
}

/** A plain one, whose family has one struct. */
export class Bag {
    size: i32 = 4;
    items: i32[] = [1];
}

export class Sack extends Bag {
    size = 9;
    items: i32[] = [];
}
