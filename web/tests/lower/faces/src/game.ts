// An interface that has fields alone, whose classes have some of them as getters; getters that only give what a field keeps;
// and patterns that set places, each with what it is where there's none
import { Events, on, Simulated, type f32, type i32 } from "@purrnet/cheetah";

export interface Shape { readonly area: f32; readonly tag: string }
export class Square implements Shape {
    tag = "square";
    constructor(public side: f32) {}
    get area(): f32 { return this.side * this.side; }
}
/** Its area is a field, and its tag none. */
export class Blob implements Shape {
    constructor(public area: f32) {}
    get tag(): string { return `blob of ${this.area}`; }
}

/** An object is written as one of these, so it's a struct, and no family. */
export interface Stats { hp: i32; armor?: i32 }
export class Foe implements Stats { hp: i32 = 3; armor: i32 = 1; }

export class Bag {
    #items: i32[] = [];
    get items(): i32[] { return this.#items; }
    add(n: i32): void { this.items.push(n); }
}

export class Table extends Simulated {
    shapes: Shape[] = [];
    stats: Stats = { hp: 1 };
    foe = new Foe();
    #bag = new Bag();
    #scores: i32[] = [];
    armor: i32 = 0;
    turn: i32 = 0;
    said: string[] = [];

    get bag(): Bag { return this.#bag; }
    get scores(): i32[] { return this.#scores; }

    @on(Events.Started) static start(): void { Table.spawn(); }

    next(): i32 { return this.turn += 1; }

    @on(Events.Spawned) fill(): void {
        this.shapes.push(new Square(2), new Blob(3));
        for (const shape of this.shapes) this.said.push(`${shape.tag} ${shape.area}`);
        const big = this.shapes.find(s => s.area > 3);
        this.said.push(big?.tag ?? "none");
        if (big instanceof Square) this.said.push(`${big.side}`);

        this.bag.add(1);
        this.bag.items.push(2);
        this.scores.push(this.bag.items.length);
        this.scores[0] += 1;

        this.stats = { hp: this.foe.hp };
        ({ armor: this.armor = this.next() } = this.stats);
        [this.armor = 1, , this.turn = this.next()] = this.scores;
        const left = this.armor ||= this.next();
        this.said.push(`${left}`);
    }
}
