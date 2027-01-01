import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

type Slot = { id: i32; weight: number };

let isBig = (n: number) => n > 5;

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
        const d = this.scores.map((s, i, all) => all.length); // expect: PTS0002 includes: Name the list itself instead
        const e = this.scores.map(s => new Map([[s, s]])); // expect: PTS0001 includes: A Map key can't be a number
        const f = this.slots.map(s => s); // expect: PTS0002 includes: Say the copy with { ...s }

        // The list's own struct: read or changed where it is, or a copy written as one
        const first = this.slots.find(s => s.id === 1);
        if (first) first.weight = 2;
        this.slots.find(s => s.id === 1)!.weight = 2;
        this.best = this.slots.find(s => s.id === 1)!; // expect: PTS0002 includes: this.best gets a copy of this.slots.find(s=>s.id===1) here, where TypeScript has one Slot in both, and refused.ts:25 changes it
        this.best = this.slots.reduce((x, y) => x.weight > y.weight ? x : y); // expect: PTS0002 includes: the list's own
        const light = this.slots.filter(s => s.weight < 1);
        light[0]!.weight = 1; // expect: PTS0002 includes: this.slots's own Slot in TypeScript and a copy in the match
        const again = [...this.slots];
        again[0]!.weight = 1; // expect: PTS0002 includes: so changing it wouldn't change this.slots
        const joined = [{ id: 1, weight: 1 }, ...this.slots];
        joined[1]!.weight = 1; // expect: PTS0002 includes: so changing it wouldn't change this.slots
        const pairs = [...new Map<string, i32>()]; // expect: PTS0002 includes: A list can't hold a Map's pairs. Loop over them: for (const [key, value] of
        const pair = pairs[0]; // (which has no type)
        this.slots.some(s => { s.weight = 1; return false; }); // expect: PTS0002 includes: s can't be changed

        // A list with no type, a part of one, and one as text
        const none = []; // expect: PTS0001 includes: Give this list a type, like const none: i32[] = [];
        const grid = [this.scores, [1, 0]]; // expect: PTS0002 includes: grid gets a copy of this.scores here
        grid[0]!.push(1);
        const rows = grid.map(r => r); // expect: PTS0002 includes: Copy it with [...r], or use r directly.
        const at = grid.indexOf(this.scores); // expect: PTS0002 includes: indexOf can't look for a list. Use findIndex, and ask for what the list has.
        const all = [this.slots].flat(); // expect: PTS0002 includes: flat can't put objects in a second list. Loop over the lists, one in the other.
        const flat = this.scores.flat(); // expect: PTS0002 includes: flat needs a list of lists. Use this.scores itself.
        const own = [0, 0];
        own[0] = this.best.weight;
        this.scores[0] = own[0]; // expect: PTS0005 includes: own[0] may be a fraction
        const late = this.slots.slice(1);
        late[0]!.weight = 1; // expect: PTS0002 includes: so changing it wouldn't change this.slots
        this.scores = this.scores.slice(this.best.weight); // expect: PTS0005 includes: this.best.weight may be a fraction
        const text = this.slots.join(); // expect: PTS0002 includes: join can't write a list of Slots as text. Loop over this.slots and add the text of each.

        // One that may not be there, and a fraction where a whole number goes
        const found: i32 = this.scores.find(s => s > 1); // expect: PTS0010
        const halves: i32[] = this.scores.map(s => s * 0.5); // expect: PTS0005
        this.scores.forEach(this.big); // expect: PTS0002 includes: Use indexing or a for...of loop

        // What a `set`, an `add` or a method gives, used where it's written
        this.names.set("a", 1).set("b", 2); // expect: PTS0002 includes: Put each on a line of its own: this.names.set("a", 1); this.names.set("b", 2);
        this.seen.add(1).add(2).add(3); // expect: PTS0002 includes: this.seen.add(1); this.seen.add(2); this.seen.add(3);
        const made = new Map<string, i32>().set("c", 3); // expect: PTS0002 includes: Put const made = new Map<string, i32>(); made.set("c", 3); on its own line
        Squad.all().push({ id: 2, weight: 1 }); // expect: PTS0002 includes: Keep what Squad.all() gives in a variable first
    }

    names = new Map<string, i32>();
    static all(): Slot[] { return [{ id: 1, weight: 2 }]; }
}
