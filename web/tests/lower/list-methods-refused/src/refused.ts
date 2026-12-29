import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

type Slot = { id: i32; weight: number };

const isBig = (n: number) => n > 5;

export class Squad extends Simulated {
    scores: i32[] = [];
    slots: Slot[] = [];
    seen: Set<i32> = new Set<i32>();
    best: Slot = { id: 0, weight: 0 };

    big(n: i32): boolean { return n > 5; }

    @simulate tick() {
        // The function is written where it's given
        const a = this.scores.filter(isBig); // expect: PTS0002 includes: Write filter's function where it's given: filter(x => isBig(x))
        const b = this.scores.some(this.big); // expect: PTS0002 includes: some(x => this.big(x))
        const c = this.slots.filter(s => s.weight); // expect: PTS0002 includes: A condition must be a boolean
        const d = this.scores.map((s, i, all) => all.length); // expect: PTS0002 includes: Name the list itself instead
        const e = this.scores.map(s => [s]); // expect: PTS0001
        const f = this.slots.map(s => s); // expect: PTS0002 includes: Say the copy with { ...s }

        // The list's own struct: read, or a copy written as one
        const first = this.slots.find(s => s.id === 1);
        if (first) first.weight = 2; // expect: PTS0002 includes: is a copy the match made of a Slot
        this.slots.find(s => s.id === 1)!.weight = 2; // expect: PTS0002 includes: this.slots.findIndex(...)
        this.best = this.slots.find(s => s.id === 1)!; // expect: PTS0002 includes: the list's own. Say the copy with { ...this.slots.find(s => s.id === 1)! }
        this.best = this.slots.reduce((x, y) => x.weight > y.weight ? x : y); // expect: PTS0002 includes: the list's own
        const light = this.slots.filter(s => s.weight < 1);
        light[0]!.weight = 1; // expect: PTS0002 includes: this.slots's own Slot in TypeScript and a copy in the match
        const again = [...this.slots];
        again[0]!.weight = 1; // expect: PTS0002 includes: so changing it wouldn't change this.slots
        const joined = [{ id: 1, weight: 1 }, ...this.slots];
        joined[1]!.weight = 1; // expect: PTS0002 includes: so changing it wouldn't change this.slots
        const ids: i32[] = [...this.seen, 1]; // expect: PTS0002 includes: Loop over it, and push what it has
        this.scores.push(...ids); // expect: PTS0002 includes: items = [...items, ...more]
        this.slots.some(s => { s.weight = 1; return false; }); // expect: PTS0002 includes: s can't be changed

        // One that may not be there, and a fraction where a whole number goes
        const found: i32 = this.scores.find(s => s > 1); // expect: PTS0010
        const halves: i32[] = this.scores.map(s => s * 0.5); // expect: PTS0005
        this.scores.forEach(s => { this.best.id += s; }); // expect: PTS0002 includes: Use indexing or a for...of loop
    }
}
