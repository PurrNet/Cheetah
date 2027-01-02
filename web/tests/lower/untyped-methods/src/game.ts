// Methods and getters that say no type: each is read with the one that TypeScript has for it.
import { Events, Match, on, Simulated, Vec3, View, type f32, type i32 } from "@purrnet/cheetah";
import { Mood, Rat, type Enemy } from "./enemy.js";

export class Den extends Simulated {
    rats: Rat[] = [];
    hits: i32 = 0;
    worth: f32 = 0;
    best: Enemy | null = null;
    said = "";

    @on(Events.Started) static start(): void { Den.spawn({}); }

    nearest() { return this.rats.find(r => !r.isDead()); }
    legs() { return this.rats.reduce((sum, r) => sum + r.legs(), 0); }
    half() { return this.hits / 2; }
    count() { return this.hits; }
    next() { return this.hits++; }
    living() { return this.rats.filter(r => r.hp > 0); }
    above() { return this.position.add(new Vec3(0, 1, 0)); }
    async wake() { await Match.wait(1); return this.legs(); }
    label() { return document.createElement("div"); } // (The page's, which only a View calls)

    @on(Events.Spawned) async fill() {
        const rat = this.nearest();
        if (rat) this.best = rat;
        this.hits = this.legs() + this.count();
        this.worth = this.half() + (this.best?.prize() ?? 0);
        const { gold, name } = Rat.spawn({}).drop();
        this.hits += gold + this.living().length + this.next();
        this.said = name + (rat?.called(7) ?? "none") + (rat ? rat.called(0) : "");
        if (rat && rat.feels() === Mood.Angry) this.position = this.above();
        if (rat) this.hits += rat.left;
        this.hits = await this.wake();
        View(() => { document.body.append(this.label()); });
    }
}
