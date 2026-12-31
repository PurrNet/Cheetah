// ...and what a function outside the classes gives, by what a list's, a Map's or a Set's own methods do.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

type Spot = { by: i32; far: number };
const sum = (list: i32[]) => list.reduce((a, b) => a + b, 0);
const first = (list: Spot[]) => list.find(p => p.by > 1)?.by ?? -1;
const over = (list: i32[], than: i32) => list.find(v => v > than);
const place = (list: i32[], of: i32) => list.indexOf(of);
const doubled = (list: i32[]) => list.map(v => v * 2);
const halves = (list: i32[]) => list.map(v => v / 2);
const left = (all: Map<string, i32>, name: string) => all.get(name) ?? 0;
const counted = (all: Map<string, i32>) => { let count = 0; for (const [, v] of all) count += v; return count; };
const seen = (all: Set<i32>) => { let count = 0; for (const v of all) count += v; return count; };

export class Teller extends Simulated {
    all: i32[] = [3, 1, 2];
    spots: Spot[] = [{ by: 2, far: 1.5 }];
    names = new Map<string, i32>();
    marks = new Set<i32>();
    last: i32 = 0;
    far = 0;

    @on(Events.Started) static start() { Teller.spawn({}); }

    @on(Events.Spawned) run() {
        this.last = sum(this.all) + first(this.spots) + place(this.all, 2) + (over(this.all, 1) ?? 0);
        this.last = doubled(this.all)[0]!;
        this.last = left(this.names, "a") + counted(this.names) + seen(this.marks);
        this.far = halves(this.all)[0]!;
    }
}
