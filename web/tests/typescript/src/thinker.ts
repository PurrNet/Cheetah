import { Events, on, Simulated, simulate, View, view, type i32 } from "@purrnet/cheetah";
import { Mind, Mood } from "./mind.js";

export const thoughts = { shown: "", sent: [] as string[] };

export class Thinker extends Simulated {
    swings: i32 = 0;
    ticks: i32 = 0;
    left = new Mind("left");
    right = new Mind("right", Mood.Cross);
    more: Mind[] = [new Mind("first")];
    named = new Map<string, Mind>();

    @on(Events.Started) static begin() { Thinker.spawn(); }
    @on(Events.Spawned) made() { this.named.set("gone", new Mind("kept", Mood.Gone)); }

    @simulate think() {
        this.left.warmth++;
        for (const mind of this.more) mind.warmth++;
        this.named.get("gone")!.warmth++;
        if (this.ticks >= 9) return;
        this.ticks++;
        this.left.tick(this);
        if (this.ticks > 4) this.right.tick(this);
        for (const mind of this.more) mind.tick(this);
        this.named.get("gone")!.go(this.left.mood);
        if (this.ticks === 9) View(() => { thoughts.sent.push(this.left.said()); });
    }

    @view draw() { thoughts.shown = `${this.left.said()}, ${this.right.said()}${this.right.cross ? "!" : ""}`; }
}
