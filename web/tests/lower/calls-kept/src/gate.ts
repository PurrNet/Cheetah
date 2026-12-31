// A call that does something is done wherever in a line it's written, in TypeScript's order, and only where TypeScript does it
import { Events, on, Simulated, simulate as tick, type i32 } from "@purrnet/cheetah";

type Pair = { a: i32; b: i32 };

export class Gate extends Simulated {
    shots: i32 = 0;
    age: i32 = 0;
    says = "";
    pair: Pair = { a: 0, b: 0 };
    pairs: Pair[] = [{ a: 1, b: 2 }];
    marks: i32[] = [1, 2, 3];
    other: Gate | null = null;

    bump(by: i32): i32 { this.shots = this.shots * 10 + by; return by; }
    found(by: i32): Gate | null { this.bump(by); return this.other; }
    pick(by: i32): Gate { this.bump(by); return this; }
    raise(by: i32): i32 { this.age += by; return this.age; }
    say(by: i32): string { this.says += by; return "said"; }
    ages(): i32 { return this.age; }

    @on(Events.Started) static begin() { Gate.spawn({}); }

    // What's asked is only whether there is one, or what it gives, and what it does is done all the same
    @tick asks() {
        if (this.other?.raise(this.bump(1)) === undefined) this.age++;
        if (this.found(1)?.raise(this.bump(2)) !== undefined) this.age++;
        if (this.found(1)?.raise(this.bump(2))) this.age++;
        if (!this.other?.raise(this.bump(1))) this.age++;
        this.age = this.found(1)?.raise(2) ? 3 : 4;
    }

    // Whose it is comes before what it's given
    @tick order() {
        this.age = this.pick(1).raise(this.bump(2));
        this.pick(1).age = this.bump(2);
        this.pick(1).age += this.bump(2);
        this.pick(1).marks[this.bump(2) % 3] = this.bump(3);
        this.pick(1).pair.a = this.bump(2);
        this.pair = { b: this.bump(1), a: this.bump(2) };
        this.marks[this.shots % 3] = this.found(1)?.raise(2) ?? 0;
        this.pick(1).age = this.shots;
        this.other!.marks[this.age % 3] = this.shots;
        this.other!.marks[this.bump(1) % 3] = this.bump(2);
        this.pick(1).pair.a = (this.shots);
    }

    // What an operator adds to is read before what's added, which may change it: another object may be this one
    @tick adds() {
        this.other!.age += this.raise(2);
        this.other!.marks[this.bump(1) % 3]! *= this.raise(2);
        this.other!.says += this.say(1);
        this.other!.age += this.ages();
    }

    // No text is taken for what the lowering marks a call by
    @tick texts() {
        this.says = "\uFDD0\uE000\uFDD1" + this.say(1) + "\uFDD0\uE001";
    }

    // A name for one that a list keeps has no line of its own, and a call that finds it has one
    @tick names() {
        const first = this.pairs[0]!;
        const same = first;
        same.a += this.bump(1);
        const found = this.pairs[this.bump(0)]!;
        found.b += 1;
    }
}
