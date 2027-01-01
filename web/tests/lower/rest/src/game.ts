// `...more` is a list in the match, which each call makes. What a call finds and what a line sets is handed on in that line,
// kept on a line before it.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

const most = (least: i32, ...all: i32[]): i32 => all.reduce((a, b) => Math.max(a, b), least);

class Item {
    hp: i32;
    constructor(hp: i32) { this.hp = hp; }
}
class Ring extends Item { power: i32 = 2; }

class Bag {
    items: i32[];
    constructor(first: i32, ...more: i32[]) { this.items = [first, ...more]; }
    put(...more: i32[]): i32 { this.items.push(...more); return this.items.length; }
}

export class Chest extends Simulated {
    all: Item[] = [new Item(1), new Ring(2)];
    rows: i32[] = [0, 2, 0];
    said = "";
    n: i32 = 0;

    next(): i32 { return ++this.n; }
    say(...words: string[]): void { this.said += words.join(" "); }
    at(by?: i32, ...more: i32[]): i32 { return (by ?? 0) + more.length; }
    find(hp: i32): Item | undefined { return this.all.find(i => i.hp === hp); }
    hpOf(hp: i32): i32 | undefined { return this.find(hp)?.hp; }

    @on(Events.Started) static start(): void { Chest.spawn({}); }

    @on(Events.Spawned) fill(): void {
        this.say("a", "b"); this.say();
        this.n = this.at() + this.at(1) + this.at(1, 2, ...this.rows);
        const twice = (...on: i32[]) => on.length * 2;
        const bag = new Bag(1, 2, 3), held = bag.put(4, this.next());
        this.n += twice(1, 2) + held + most(1, 5, 3);

        const hp = this.find(2)?.hp, isRing = this.find(2) instanceof Ring;
        this.say(`${this.n} ${this.hpOf(1)} ${hp}`, isRing ? "ring" : "item");
        this.n = this.rows[this.next() % 3] ||= 9;
        const first = this.rows[this.n % 3] += this.next();
        this.n = Math.max(3, this.find(first)?.hp ?? 0);
    }
}
