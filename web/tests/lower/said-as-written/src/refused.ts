// A line that the lowering reads as another is said as it's written here.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

enum Kind { Rat = "rat", Orc = "orc" }

const half = (...all: number[]) => all.length / 2;

export class Squad extends Simulated {
    marks: i32[] = [];
    weights: number[] = [];
    best: i32 = 0;
    place = 1.6;
    ready = false;

    share(...all: number[]) { return all.length / 2; }

    @on(Events.Spawned) begin() {
        this.best = this.marks.at(this.place)!; // expect: PTS0005 includes: at needs a whole number, and this.place may be a fraction. Use Math.trunc(this.place).
        this.best = this.marks.at(1.5)!; // expect: PTS0005 includes: at needs a whole number, and 1.5 may be a fraction. Use Math.trunc(1.5).
        this.best = this.marks.at(this.place / 2)!; // expect: PTS0005 includes: and this.place / 2 may be a fraction. Use Math.trunc(this.place / 2).
        this.best = this.weights.at(-1)!; // expect: PTS0005 includes: this.weights.at(-1)! may be a fraction
        this.best = this.weights[this.weights.length - 1]!; // expect: PTS0005 includes: this.weights[this.weights.length - 1]! may be a fraction
        this.best = this.weights.at(this.best)!; // expect: PTS0005 includes: this.weights.at(this.best)! may be a fraction
        this.best = this.weights.filter(w => w > 1).at(-1)!; // expect: PTS0005 includes: this.weights.filter(w => w > 1).at(-1)! may be a fraction
        this.best = this.weights.concat([0.5])[1]!; // expect: PTS0005 includes: this.weights.concat([0.5])[1]! may be a fraction
        this.best = Array.from({ length: 3 }, (_, i) => i / 2)[1]!; // expect: PTS0005 includes: Array.from({ length: 3 }, (_, i) => i / 2)[1]! may be a fraction
        this.best = Number(this.ready) / 2; // expect: PTS0005 includes: Number(this.ready) / 2 may be a fraction
        this.best %= this.share(1, this.place); // expect: PTS0005 includes: Use this.best = Math.trunc(this.best % this.share(1, this.place)).
        this.best = half(1, this.place); // expect: PTS0005 includes: half(1, this.place) may be a fraction
        new Array(3).fill(0).push(1); // expect: PTS0002 includes: new Array(3).fill(0) gives the match a copy
        Object.values(Kind).push(Kind.Rat); // expect: PTS0002 includes: Object.values(Kind) gives the match a copy
    }
}
