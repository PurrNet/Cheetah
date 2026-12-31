// A class with a constructor, which the match runs: the page has the object it made, and nothing of the constructor but its View.
import { command, Events, local, on, Simulated, View, type f32, type i32, type Sender } from "@purrnet/cheetah";

export const forged = { views: [] as string[] };

export class Blade extends Simulated {
    edge: i32 = 3;
    keen: i32 = this.edge * 2;
    @local swings = 5;

    constructor(readonly by: i32, private length: f32 = 1.5) {
        super();
        this.edge += by;
        const edge = this.edge;
        View(() => { forged.views.push(`${edge} ${this.by} ${this.swings}`); });
    }

    /** The page's to call too: it changes nothing. */
    reach(): f32 { return this.length * 2; }
}

export class Forge extends Simulated {
    blade: Blade | null = null;
    @on(Events.Started) static begin() { new Forge(); }
    @command make(by: i32, _sender?: Sender) { this.blade = new Blade(by); }
}
