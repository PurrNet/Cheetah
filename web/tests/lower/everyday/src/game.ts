// Forms that say what another does, each read as that one: `do ... while`, `Boolean(...)`, `concat`, and the names of a constant object.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

type Stat = { hp: i32; name: string };
const STATS: Record<string, Stat> = { rat: { hp: 1, name: "Rat" }, orc: { hp: 3, name: "Orc" } };
const PRICES = { sword: 5, bow: 3 };
enum Kind { Rat = "rat", Orc = "orc" }

export class Stall extends Simulated {
    items: i32[] = [1, 2];
    more: i32[] = [3];
    word = "bow";
    said = "";
    n: i32 = 0;
    open = true;

    @on(Events.Started) static start(): void { Stall.spawn({}); }

    @on(Events.Spawned) fill(): void {
        do { this.n++; } while (this.n < 3);
        do {
            this.n += 2;
            if (this.n % 5 === 0) continue;
            this.said += "a";
        } while (this.n < 12);
        if (Boolean(this.n) && Boolean(this.word)) this.n += Number(this.open);
        this.items = this.items.concat(this.more, 4);
        const all = Array.from(this.items);
        all.push(this.n);
        this.n = all.length;
        const i = this.n - 4;
        this.n += this.items.at(-1)! + (this.items.at(i) ?? 0) + (this.more.filter(m => m > 9).at(-1) ?? 1);
        if (this.word.at(-1) === "w") this.n += Math.floor(Math.hypot(this.n, 4, i));
        for (const item in PRICES) this.said += item;
        if (this.word in PRICES) this.said += Object.keys(PRICES).join();
        for (const [kind, stat] of Object.entries(STATS)) this.said += `${kind} ${stat.name} ${stat.hp}`;
        for (const { hp } of Object.values(STATS)) this.n += hp;
        for (const kind of Object.values(Kind)) this.said += kind;
    }
}
