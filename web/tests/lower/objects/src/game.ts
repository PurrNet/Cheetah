// Each type with no name is one struct for all that the code gives to each other, and the game's own where one is given to that.
import { Events, on, Simulated, simulate, type f32, type i32 } from "@purrnet/cheetah";
import { CONFIG, span, STATS, WAVES, type Cell } from "./kinds.js";

export class Bag {
    slots: { id: i32; left: f32 }[] = [];
    ends() { return { first: this.slots.length > 0, last: this.slots.length - 1 }; }
}

export class Game extends Simulated {
    n: i32 = 0; text = ""; f: f32 = 0; list: i32[] = [3, 1, 2]; kind: keyof typeof STATS = "rat"; bag = new Bag();
    spots: { x: f32; y: f32 }[] = []; cells: Cell[] = []; last: { by: i32; text: string } | null = null; size = { w: 4, h: 2.5 };
    seen = new Map<string, { at: i32 }>();

    @on(Events.Started) static start() { Game.spawn(); }

    // Fields and what is put in them, in any order of their names
    @simulate fields() {
        this.spots.push({ y: 2, x: 0.5 });
        this.last = { text: "a", by: this.n };
        this.last.by += 1;
        this.size.w *= 2;
        this.seen.set("a", { at: 1 });
        this.bag.slots.push({ id: this.n, left: 0.5 });
    }

    // A method's own: a number is whole where all it gets is, whatever others of the same names have
    @simulate own() {
        const tile = { x: Math.floor(this.f / 2), y: 1 }, middle = { x: this.f / 2, y: 0.5 };
        this.n = this.list[tile.x]!;
        this.f = middle.x + middle.y;
        let best = { id: -1, far: 99.5 };
        for (const v of this.list) if (v < best.far) best = { id: v, far: v / 2 };
        this.n = best.id;
        const all = this.list.map((v, i) => ({ v, i })).filter(e => e.v > 1);
        for (const e of all) this.n += e.v * e.i;
        const deep = { at: { x: 1 }, tags: ["a"], byId: new Map<i32, string>() };
        deep.at.x = 5;
        deep.byId.set(deep.at.x, "b");
        this.n = deep.at.x;
    }

    // One given to the game's own type is of it, through a variable, a loop and a condition
    @simulate given() {
        const one = { x: 1, y: 2 };
        this.cells.push(one);
        const either = this.n > 0 ? { x: 1, y: 2 } : { x: 3, y: 4 };
        this.cells.push(either);
        for (const c of [{ x: 5, y: 6 }]) this.cells.push(c);
        const moved = { ...this.cells[0]!, x: 7 };
        this.n = moved.x;
    }

    // What a function and a method give
    @simulate gives() {
        const { min, max } = span(this.list);
        this.n = this.list[min]! + max;
        const ends = this.bag.ends();
        if (ends.first) this.n = ends.last;
        const at = this.find(3);
        if (at) this.n = at.i;
        const half = (v: i32) => ({ v, half: v / 2 });
        this.f = half(3).half;
    }
    find(id: i32) { for (const [i, v] of this.list.entries()) if (v === id) return { v, i }; return null; }

    // Constants outside the classes, by a place and by a key that change, and whole
    @simulate constants() {
        const wave = WAVES[this.n]!, stat = STATS[this.kind];
        this.n = wave.count + stat.hp;
        this.f = STATS[this.kind].hp + CONFIG.ship.size;
        const ship = CONFIG.ship, drop = CONFIG.drops[0]!;
        this.f = ship.at.x;
        this.text = drop.kind;
        const mine = WAVES.map(w => ({ ...w, left: w.count }));
        mine[0]!.left -= 1;
        this.f = mine[0]!.left;
    }

    // What is written after a spread takes its place, and what is before it runs first
    @simulate spreads() {
        const p = { a: 1, b: 2 }, q = { ...p, b: this.next(), c: this.next() };
        const r = { id: this.next(), ...this.pair() };
        this.n = q.a + q.b + q.c + r.id + r.v;
    }
    next(): i32 { this.n += 1; return this.n; }
    pair() { return { v: this.next(), w: 0.5 }; }

    // A field that may be missing
    @simulate maybe() { this.n = this.opt({ y: 5 }) + this.opt({ x: 1, y: 5 }); }
    opt(o: { x?: i32; y: i32 }): i32 { return (o.x ?? 7) * 10 + o.y; }
}
