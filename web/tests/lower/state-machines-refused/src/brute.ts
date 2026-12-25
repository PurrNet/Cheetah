import { Simulated, StateMachine, simulate, type i32 } from "@purrnet/cheetah";

export enum Mood { Calm, Rage }

export class Brute extends Simulated {
    mood: Mood = Mood.Calm;
    count: i32 = 0;
    other: Brute | null = null;

    static readonly countHeld = StateMachine.of<Brute, i32>(g => g.count) // expect: PTS0004
        .state(0, { simulate: g => g.rest() });
    static readonly doubled = StateMachine.of<Brute, Mood>(g => g.mood)
        .state(Mood.Calm, { simulate: g => g.rest() })
        .state(Mood.Calm, { simulate: g => g.rest() }); // purrc's to say: the state twice
    static readonly withArgument = StateMachine.of<Brute, Mood>(g => g.mood)
        .state(Mood.Calm, { simulate: g => g.hit(2) }); // expect: PTS0004
    static readonly unknownPart = StateMachine.of<Brute, Mood>(g => g.mood)
        .state(Mood.Calm, { update: g => g.rest() }); // expect: PTS0010 PTS0004
    static notReadonly = StateMachine.of<Brute, Mood>(g => g.mood) // expect: PTS0004
        .state(Mood.Calm, { simulate: g => g.rest() });
    static readonly fine = StateMachine.of<Brute, Mood>(g => g.mood)
        .state(Mood.Calm, { simulate: g => g.rest() })
        .state(Mood.Rage, { enter: g => g.rest() });

    @simulate
    tick(): void {
        if (this.other !== null) Brute.fine.run(this.other); // expect: PTS0002
    }

    rest(): void {
        this.count += 1;
    }

    hit(amount: i32): void {
        this.count += amount;
    }
}
