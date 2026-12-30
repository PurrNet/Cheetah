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
    hit(by: i32): i32 { return by; } // expect: PTS0002 includes: Write by?: here too
}

export class Bag extends Simulated {
    hp: i32 = 3;
    best?: i32;
    last: i32 | null = null;
    any?: i32 | null;
    slot?: Slot;
    kept: Slot = { n: 1 };
    list: (i32 | null)[] = []; // expect: PTS0001
    byId: Map<i32, i32 | undefined> = new Map(); // expect: PTS0001

    // Null and left out are one in the match, and two in TypeScript
    both(n: i32 | null = 3) {} // expect: PTS0002 includes: can't tell apart

    @simulate tick() {
        const a = this.hp ?? 1; // expect: PTS0002 includes: always has a value
        if (this.hp === undefined) return; // expect: PTS0002 includes: declare it hp?: i32 if
        if (this.owner === undefined) return; // expect: PTS0002 includes: Use this.owner === noPlayer.
        if (this.kept !== null) return; // expect: PTS0002 includes: declare it kept: Slot | null if
        this.hp ??= 4; // expect: PTS0002 includes: would never set it
        if (this.best === null) return; // expect: PTS0002
        if (this.last === undefined) return; // expect: PTS0002
        if (this.any === null) return; // expect: PTS0002 includes: Use this.any == null
        this.hp = this.best || 3; // expect: PTS0002 includes: Use this.best ?? 3, which gives 3 where it has no value.
        this.hp = this.best; // expect: PTS0002 PTS0010
        this.slot = this.other();
        let later; // expect: PTS0002 includes: needs a type
        this.both();
        Wolf.spawn().hit(1);
        for (const foe of Foe.findAll()) foe.hit();
    }
    other(): Slot | undefined { return this.slot; } // expect: PTS0002 includes: { ...this.slot }
}
