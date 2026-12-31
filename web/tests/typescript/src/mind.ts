// A class of the game's own that is no simulated one: the match keeps its objects in a field, a list and a Map, and the
// page reads them with their methods. Nothing of the page's names it, so it is the build that loads it.
import type { f32, i32 } from "@purrnet/cheetah";
import type { Thinker } from "./thinker.js";

export enum Mood { Calm, Cross, Gone }

export class Mind {
    mood = Mood.Calm;
    changes: i32 = 0;
    warmth: f32 = 0; // One more each tick
    #heat: f32 = 0;

    constructor(readonly name: string = "", mood: Mood = Mood.Calm) { this.mood = mood; }

    get cross(): boolean { return this.mood === Mood.Cross; }

    /** The match sets it, and the page that reads it asks the same getter. */
    get heat(): f32 { return this.#heat; }
    set heat(to: f32) { this.#heat = Math.max(0, to); }

    go(next: Mood): boolean {
        if (this.mood === next) return false;
        this.mood = next;
        this.changes++;
        return true;
    }

    tick(self: Thinker): void {
        this.heat += 0.5;
        if (this.heat < 2) return;
        this.heat = -1;
        if (this.go(this.cross ? Mood.Calm : Mood.Cross)) self.swings++;
    }

    said(): string { return `${this.name} is ${Mood[this.mood]!.toLowerCase()} after ${this.changes}`; }
}
