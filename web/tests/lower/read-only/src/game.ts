// `readonly` and its other spellings say nothing to the match: a list, a Map, a Set or an object is what it is without them.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

type Spot = { by: i32; far: number };
type Ids = readonly i32[];

const STEPS = [4, 6, 9] as const;
const ODD: ReadonlyArray<i32> = [1, 3, 5];
const total = (list: readonly i32[]) => { let sum: i32 = 0; for (const v of list) sum += v; return sum; };
const half = (list: ReadonlyArray<i32>) => list[0]! / 2;

class Bag {
    constructor(readonly held: readonly i32[], readonly spot: Readonly<Spot>) {}
    sum(): i32 { return this.held.reduce((a, b) => a + b, 0) + this.spot.by; }
}

export class Reader extends Simulated {
    all: i32[] = [3, 1, 2];
    held: Ids = [7, 8];
    none: readonly i32[] | null = null;
    left = new Map<string, i32>();
    kept: ReadonlyMap<string, i32> = new Map<string, i32>();
    seen = new Set<i32>();
    one: Readonly<Spot> = { by: 5, far: 0.25 };
    sum: i32 = 0;
    far = 0;

    get read(): readonly i32[] { return this.all; }
    at(spot: Readonly<Spot>): number { return spot.by / 2 + spot.far; }
    size(list?: readonly i32[]): i32 { return list ? list.length : -1; }
    look(map: ReadonlyMap<string, i32>, set: ReadonlySet<i32>): i32 { return (map.get("a") ?? 0) + (set.has(2) ? 1 : 0); }

    @on(Events.Spawned) run() {
        this.sum = total(this.all) + total(STEPS) + total(ODD) + this.size() + this.size(this.read);
        this.far = half(this.held) + this.at(this.one) + this.at({ by: 1, far: 0.5 });
        this.held = [...this.held, 5];
        this.none = this.all.filter(v => v > 1);
        this.one = { ...this.one, by: 2 };
        this.kept = new Map(this.left);
        const bag = new Bag([1, 2], { by: 4, far: 1 });
        this.sum += this.look(this.left, this.seen) + bag.sum();
    }
    @on(Events.Started) static begin() { Reader.spawn({ }); }
}
