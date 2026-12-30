import { command, defineEntity, simulate, Simulated, Vec3, withOwnership, type i32 } from "@purrnet/cheetah";

type Slot = { n: i32; at?: Vec3 };

export class Ballot extends Simulated { vote: i32 = 0; }

export class Booth extends Simulated {
    open: boolean = false;

    // A ballot beside this one is no parameter that a command is given by itself
    @command @withOwnership cast(choice: i32, ballot?: Ballot) {} // expect: PTS0002 includes: put cast on Ballot
}
export const Voting = defineEntity({ booth: Booth, ballot: Ballot });

export class Foe extends Simulated {
    hit(by?: i32): i32 { return by ?? 0; }
}
export class Wolf extends Foe {
    hit(by: i32): i32 { return by; } // expect: PTS0002 includes: Foe.hit can be called without by, so Wolf.hit must allow it. Write by? here too.
}

export class Bag extends Simulated {
    hp: i32 = 3;
    best?: i32;
    last: i32 | null = null;
    any?: i32 | null;
    slot?: Slot;
    kept: Slot = { n: 1 };
    list: (i32 | null)[] = []; // expect: PTS0001 includes: A list can't hold null. Use a type with an optional field: type Slot = { value?: i32 }.
    byId: Map<i32, i32 | undefined> = new Map(); // expect: PTS0001

    // Null and left out are one in the match, and two in TypeScript
    both(n: i32 | null = 3) {} // expect: PTS0002 includes: n can't be optional and null too. Write n: i32 | null = null.

    @simulate tick() {
        const a = this.hp ?? 1;
        if (this.hp === undefined) return;
        if (this.owner === undefined) return; // expect: PTS0002 includes: this.owner is noPlayer when empty, never undefined. Use === noPlayer.
        if (this.kept === null) return;
        this.hp ??= 4;
        if (this.best === null) return; // expect: PTS0002 includes: this.best is undefined when empty, never null. Use === undefined.
        if (this.last === undefined) return; // expect: PTS0002 includes: this.last is null when empty, never undefined. Use === null.
        if (this.any === null) return; // expect: PTS0002 includes: this.any can be null or undefined, and the match can't tell which. Use == null.
        this.hp = this.best || 3; // expect: PTS0002 includes: this.best can be undefined. Use ?? instead of ||.
        this.hp = this.best; // expect: PTS0002 PTS0010
        this.slot = this.other();
        let later; // expect: PTS0002 includes: later needs a type or a value, like let later: f32.
        this.both();
        Wolf.spawn().hit(1);
        for (const foe of Foe.findAll()) foe.hit();
    }
    other(): Slot | undefined { return this.slot; } // expect: PTS0002 includes: { ...this.slot }
}
