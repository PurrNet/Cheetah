// `hp!: i32;` with no value is nothing at all where the project keeps fields as TypeScript did before JavaScript had them.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

export class Enemy extends Simulated {
    hp: i32 = 3;
    speed = 2;
}

export class Rat extends Enemy {
    hp!: i32;
    speed = 4;
    constructor(public legs: i32) { super(); }

    @on(Events.Started) static open() { new Rat(4); }
}
