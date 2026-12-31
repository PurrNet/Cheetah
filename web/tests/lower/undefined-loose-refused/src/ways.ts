import { on, Events, Simulated, simulate, type i32 } from "@purrnet/cheetah";

export class Unit extends Simulated {
    n: i32 = 0;
    next: Unit;
    gone: Unit = null;
    both: Unit;
    given: Unit;
    late: i32;

    @on(Events.Spawned) made() {
        this.both = null;
        this.take(null);
        this.take(undefined);
    }

    take(unit: Unit) { this.given = unit; }
    pick(k: i32): Unit { return k > 3 ? null : k > 1 ? this.next : this; }

    @simulate think() {
        if (this.gone === undefined) this.n++; // expect: PTS0002 includes: this.gone is null when empty, never undefined. Use === null.
        if (this.both !== undefined) this.n++; // expect: PTS0002 includes: this.both can be null or undefined, and the match can't tell which. Use != null.
        if (this.given === undefined) this.n++; // expect: PTS0002 includes: this.given can be null or undefined, and the match can't tell which. Use == null.
        if (typeof this.both === "undefined") this.n++; // expect: PTS0002 includes: this.both can be null or undefined, and the match can't tell which. Use == null.
        const unit = this.pick(this.n);
        if (unit === undefined) this.n++; // expect: PTS0002 includes: unit can be null or undefined, and the match can't tell which. Use == null.
        if (this.late === undefined) this.n++; // expect: PTS0002 includes: this.late is 0 until it's set, never undefined. Write late?: i32.
        if (this.both == null || this.given == undefined) this.n++;
    }
}
