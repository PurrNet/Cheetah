// A Map and a Set that start with something, `x | 0` and `~~x`
import { Events, on, Simulated, simulate, type f32, type i32 } from "@purrnet/cheetah";

enum Kind { Sword, Bow, Axe }
type Stock = { count: i32; names: string[] };

// One that nothing changes: what a key has is asked with no Map made
const PRICES = new Map([["sword", 10], ["bow", 5]]);
const WORDS: ReadonlyMap<Kind, string> = new Map([[Kind.Sword, "sword"], [Kind.Bow, "bow"]]);
const LOUD = new Set([1, 2]);

export class Shop extends Simulated {
    gold: i32 = 40;
    at: f32 = 2.75;
    row: i32[] = [1, 2, 3];
    cooldowns = new Map([["dash", 1.5], ["jump", 0]]);
    levels: Map<Kind, i32> = new Map([[Kind.Sword, 1], [Kind.Bow, 2]]);
    stock = new Map<string, Stock>([["bow", { count: 2, names: ["long"] }]]);
    seen = new Set(["sword"]);

    @simulate tick() {
        this.gold -= PRICES.get("bow") ?? 0;
        if (PRICES.has(WORDS.get(Kind.Axe) ?? "none") || LOUD.has(this.gold)) this.gold = 0;
        for (const [name, price] of PRICES) this.cooldowns.set(name, price);
        this.stock.get("bow")!.names.push("short");
        for (const [name, stock] of [...this.stock]) {
            stock.count -= 1;
            if (stock.count < 1) this.stock.delete(name);
        }
    }

    @on(Events.Started) static open() {
        Shop.spawn({});
    }

    @on(Events.Spawned) start() {
        this.levels = new Map([[Kind.Axe, this.gold], [this.gold > 3 ? Kind.Bow : Kind.Sword, this.total(new Map([["a", 1], ["b", this.gold]]))]]);
        const marks = new Map<i32, i32[]>([[1, [4]], [2, []]]), odd = new Set([1, 3, 5]);
        marks.get(2)!.push(odd.size);
        this.row[this.at | 0] = ~~(this.at * 2);
        this.gold = (this.gold / 3 | 0) + (this.at >> 0) + (Math.floor(this.at) & 1);
    }

    total(of: ReadonlyMap<string, i32>): i32 {
        let sum = 0;
        for (const n of of.values()) sum += n;
        return sum;
    }
}
