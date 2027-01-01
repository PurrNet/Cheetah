import { Events, on, simulate, Simulated, Vec3, worker, type i32 } from "@purrnet/cheetah";

type Slot = { id: i32; weight: number; name: string };

export class Unit extends Simulated {
    hp: i32 = 10;
    heal() { this.hp += 1; }
    pop() { this.hp = 0; }
}

export class Squad extends Simulated {
    scores: i32[] = [];
    times: number[] = [];
    names: string[] = [];
    units: Unit[] = [];
    slots: Slot[] = [];
    total: i32 = 0;
    average = 0;
    any = false;
    said = "";
    best: Slot = { id: 0, weight: 0, name: "" };

    @on(Events.Started)
    static start() { Squad.spawn(); }

    living(unit: Unit): boolean { return unit.hp > 0; }

    @simulate tick() {
        const limit: i32 = 3;

        // (A unit's own, by a name that lists have one by too)
        for (const u of this.units) u.pop();
        this.units.forEach(u => u.pop());

        // Whether some, or every one, of them; how many, with no list made to count them
        this.any = this.scores.some(s => s > limit) && this.scores.every(s => s >= 0);
        if (!this.units.some(u => this.living(u))) this.total = 0;
        this.total = this.scores.filter(s => s > limit).length;
        while (this.scores.some(s => s < 0)) this.scores.splice(this.scores.findIndex(s => s < 0), 1);

        // A list of those that pass, and of what the function gives: an i32's, a number's, a string's, a vector's
        this.scores = this.scores.filter((s, i) => s > 0 && i % 2 === 0);
        const doubled: i32[] = this.scores.map(s => s * 2);
        const halves = this.scores.map((s, i) => s * 0.5 + i);
        const places = this.times.map(t => new Vec3(t, 0, 0));
        this.names = this.slots.filter(s => s.weight > 1).map(s => s.name);
        const ones = this.scores.map(() => 1);
        this.average = halves.length + places.length + doubled.length + ones.length;

        // A total: whole from 0 while what's added is, a fraction where it isn't, an i32 where one is asked for
        this.total = this.scores.reduce((sum, s) => sum + s, 0);
        const sum: i32 = this.scores.reduce((all, s) => all + s, 0);
        this.average = this.scores.reduce((all, s) => all + s * 0.5, 0) + sum;
        const most = this.scores.reduce((a, b) => Math.max(a, b));
        this.said = this.names.reduce((line, name, i) => line + (i > 0 ? ", " : "") + name, "");
        const spread = this.times.reduce((all, t) => { all.push(t + most); return all; }, [] as number[]);
        this.times = [...spread];

        // ...and a new list of one and more, or of two
        this.scores = [...this.scores, 3];
        this.slots = [{ id: 0, weight: 1, name: "new" }, ...this.slots];
        this.times = [0.5, 1, ...this.times, most, ...spread];
        for (const s of [...this.scores, 4]) this.average += s;

        // The first that passes, which may not be there
        const hurt = this.units.find(u => u.hp < 5);
        if (hurt) hurt.heal();
        const high = this.scores.find(s => s > 100) ?? 0;
        const slot = this.slots.find(s => s.id === high);
        if (slot !== undefined) this.average += slot.weight;
        const at = this.slots.findIndex(s => s.id === 3);
        if (at >= 0) this.slots[at]!.weight += 1;

        // The last and the first taken out, which an empty list has none of
        const last = this.scores.pop();
        if (last === undefined) return;
        this.average += last;
        const waited = this.times.shift();
        if (undefined !== waited && waited > 3) this.average += waited;
        const spent = this.slots.shift();
        if (spent != null) {
            spent.weight -= 1;
            this.slots.push(spent);
        }
        const longest = this.times.pop();
        this.average += longest ?? 5;
        const named = this.names.pop();
        this.said = named ?? "none";
        this.best = { ...this.slots.reduce((a, b) => a.weight > b.weight ? a : b) };

        // A function of several lines, that returns early
        const odd = this.scores.filter(s => {
            if (s < 0) return false;
            const rest = s % 2;
            for (const other of this.scores) {
                if (other === s * 2) return false;
            }
            return rest === 1;
        });
        this.total += odd.length;
        for (const unit of this.units.filter(u => u.hp > 0)) unit.heal();

        // Loops over what a list's filter, sort or slice gives, whose lines change the list's own
        for (const s of this.slots.filter(s => s.weight > 1)) s.weight -= 1;
        for (const s of [...this.slots].sort((a, b) => b.weight - a.weight).slice(0, 3)) s.id = this.total++;
        this.slots.filter(s => s.weight < 0).forEach(s => { this.slots.splice(this.slots.indexOf(s), 1); });

        // One of the list's own that a line picks, or that a let has after a loop, changed and then taken out
        const top = [...this.slots].sort((a, b) => b.weight - a.weight)[0];
        if (top) top.weight -= 1;
        let light = this.slots[0]!;
        for (const s of this.slots) if (s.weight < light.weight) light = s;
        light.weight += 1;
        this.slots = this.slots.filter(s => s !== light);

        // ...and in the line that picks it, and the objects of a list that the loop's line makes
        [...this.slots].sort((a, b) => a.weight - b.weight)[0]!.weight += 1;
        for (const s of this.scores.map(n => ({ id: n, weight: 1, name: "" }))) {
            s.weight += this.slots.length;
            this.slots.push(s);
        }

        // One in another's
        this.any = this.scores.some(s => this.slots.some(one => one.id === s));
    }

    @worker static async largest(values: i32[]): Promise<i32> {
        return values.filter(v => v > 0).reduce((a, b) => a > b ? a : b);
    }
}
