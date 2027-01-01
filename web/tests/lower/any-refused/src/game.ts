// `any`: what to write in its place, where all that the code gives it is of one type.
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Clip } from "./page.js";

enum Mood { Calm, Angry }
type Slot = { n: i32; what: any }; // expect: PTS0001 includes: what has the type any. Write what: string.

export class Machine {
    power: any = 2.5; // expect: PTS0001 includes: power has the type any. Write power: number.
}

export class Enemy extends Simulated {
    length: any; // expect: PTS0001 includes: length has the type any. Write length: i32.
    speed: any = 2; // expect: PTS0001 includes: speed has the type any. Write speed: number.
    title: any; // expect: PTS0001 includes: title has the type any. Write title: string.
    open: any = false; // expect: PTS0001 includes: open has the type any. Write open: boolean.
    mood: any = Mood.Calm; // expect: PTS0001 includes: mood has the type any. Write mood: Mood.
    at: any; // expect: PTS0001 includes: at has the type any. Write at: Vec3.
    target: any = null; // expect: PTS0001 includes: target has the type any. Write target: Enemy | null.
    first: unknown; // expect: PTS0001 includes: first has the type unknown. Write first: i32.
    items: any[] = []; // expect: PTS0001 includes: items has the type any[]. Write items: i32[].
    names: Array<any> = ["a"]; // expect: PTS0001 includes: names has the type Array<any>. Write names: Array<string>.
    lines: any; // expect: PTS0001 includes: lines has the type any. Write lines: string[].
    clip: any; // expect: PTS0001 includes: clip has the type any. Write clip: Clip.
    left?: any; // expect: PTS0001 includes: left has the type any. Write left: i32.
    slots: Slot[] = [{ n: 1, what: "axe" }];
    machine = new Machine();
    stats = { hp: 3, by: 1.5 };
    // Of several types, of one with no name, or given nothing
    mixed: any = 1; // expect: PTS0001 includes: mixed has the type any. Give it one.
    other: any; // expect: PTS0001 includes: other has the type any. Give it one.
    never: any; // expect: PTS0001 includes: never has the type any. Give it one.
    copied: any; // expect: PTS0001 includes: copied has the type any. Give it one.
    kept: any; // expect: PTS0001 includes: kept has the type any. Give it one.
    empty: any[] = []; // expect: PTS0001 includes: empty has the type any[]. Give it one.
    taken = JSON.parse("1"); // expect: PTS0001 includes: taken has the type any. Give it one.
    byName: Map<string, any> = new Map(); // expect: PTS0001 includes: Map<string, any> holds any. Write a type in its place.
    byKey = new Map<string, any>(); // expect: PTS0001 includes: new Map<string, any>() holds any. Write a type in its place.

    constructor(by: any, public mass: any) { // expect: PTS0001 PTS0001
        super();
    }

    @on(Events.Spawned) begin() {
        const word: any = "x"; // expect: PTS0001 includes: word has the type any. Write word: string.
        this.length = this.slots.length;
        this.length = 0;
        this.speed = this.stats.by;
        this.title = `n${this.slots.length}`;
        this.at = new Vec3(1, 2, 3);
        if (this.open) this.target = this;
        this.first ??= 4;
        this.items.push(3, ...this.ways());
        this.items[0] = 2;
        this.names = ["b"];
        this.lines = this.title.split(",") as string[];
        this.clip = new Clip();
        this.left = this.open ? 1 : undefined;
        this.mixed = "two";
        this.other = { hp: 3 };
        this.copied = this.never;
        this.kept = this.stats;
        new Enemy(3, 0.5);
        this.hurt(2, "fire");
        this.hurt(3, 4);
        void word;
        if (this.worth() === this.odd()) this.open = true;
    }

    ways(): i32[] { return [1, 2]; }
    hurt(by: any, how: any) { // expect: PTS0001 PTS0001
        this.stats.hp -= by;
        return how;
    }
    worth(): any { return this.slots.length; } // expect: PTS0001 includes: worth gives any. Write what it gives: i32.
    odd(): any { return this.open ? 1 : "a"; } // expect: PTS0001 includes: odd gives any. Write what it gives.
}
