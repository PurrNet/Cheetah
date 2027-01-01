import { Events, on, Simulated, simulate, View, view, type i32 } from "@purrnet/cheetah";
import { Mind, Mood } from "./mind.js";

export const thoughts = { shown: "", sent: [] as string[], left: "" };

export class Thinker extends Simulated {
    swings: i32 = 0;
    ticks: i32 = 0;
    #most: i32 = 0;
    left = new Mind("left");
    right = new Mind("right", Mood.Cross);
    more: Mind[] = [new Mind("first")];
    named = new Map<string, Mind>();
    /** Undefined until they're set, which their types don't say: one is, and one never. */
    rival!: Thinker;
    absent!: Thinker;

    @on(Events.Started) static begin() { Thinker.spawn(); }
    @on(Events.Spawned) made() {
        this.named.set("gone", new Mind("kept", Mood.Gone));
        this.most = 9;
        if (this.rival === undefined && typeof this.absent === "undefined") this.rival = this;
    }

    get done(): boolean { return this.ticks >= this.#most; }
    /** It changes the match, so the page can't read it. */
    get next(): i32 { this.ticks++; return this.ticks; }
    get most(): i32 { return this.#most; }
    set most(to: i32) { this.#most = to; View(() => { thoughts.left = `${this.most} of ${this.#most}, ${to}`; }); }
    static get kinds(): i32 { return 3; }

    @simulate think() {
        this.left.warmth++;
        for (const mind of this.more) mind.warmth++;
        this.named.get("gone")!.warmth++;
        if (this.done) return;
        if (this.next > 9) return;
        this.left.tick(this);
        if (this.ticks > 4) this.right.tick(this);
        for (const mind of this.more) mind.tick(this);
        this.named.get("gone")!.go(this.left.mood);
        if (this.ticks === 9) View(() => { thoughts.sent.push(this.left.said()); });
    }

    @view draw() { if (this.done && this.#most === 9) thoughts.shown = `${this.left.said()}, ${this.right.said()}${this.right.cross ? "!" : ""}`; }
}
