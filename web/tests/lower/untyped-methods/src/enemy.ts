import { Simulated, type i32 } from "@purrnet/cheetah";

export enum Mood { Calm, Angry }

export class Enemy extends Simulated {
    hp: i32 = 3;
    mood = Mood.Calm;
    names: string[] = ["a", "b"];

    isDead() { return this.hp <= 0; }
    prize() { return 1; } // (A Rat's is no whole number, so none of them is said to be)
    legs() { return 2; }
    feels() { return this.mood; }
    drop() { return { gold: this.hp * 2, name: "coin" }; }
    called(i: i32) { return this.names[i]; }
    get left() { return this.hp; }
}

export class Rat extends Enemy {
    prize() { return 2.5; }
    legs() { return 4; }
}
