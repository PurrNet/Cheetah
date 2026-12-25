import { Simulated, StateMachine, simulate, view, type i32 } from "@purrnet/cheetah";

export enum Twin { A = 0, B = 0 }
export enum Phase { Up, Down }

export class Base extends Simulated {
    phase: Phase = Phase.Up;
    count: i32 = 0;
    twin: Twin = Twin.A;

    static readonly sameValue = StateMachine.of<Base, Twin>(g => g.twin)
        .state(Twin.A, { simulate: g => g.rest() })
        .state(Twin.B, { simulate: g => g.rest() }); // purrc's to say: one value twice
    static readonly neverRun = StateMachine.of<Base, Phase>(g => g.phase) // purrc's to say: never run
        .state(Phase.Up, { simulate: g => g.rest() });
    static readonly fine = StateMachine.of<Base, Phase>(g => g.phase)
        .state(Phase.Up, { simulate: g => g.rest() })
        .state(Phase.Down, { simulate: g => g.climb() });
    static readonly otherClass = StateMachine.of<Other, Phase>(g => g.phase) // expect: PTS0004
        .state(Phase.Up, { simulate: g => g.nothing() });

    @simulate
    tick(): void {
        Base.fine.run(this);
        this.count += Base.neverRun.ticksIn(this);
    }

    rest(): void {
        this.count += 1;
    }

    climb(): void {
        this.count += 2;
    }

    fine_Run(): void { // expect: PTS0004
        this.count = 0;
    }

    @view
    show(): void {
        console.log(Base.fine.ticksIn(this)); // expect: PTS0007
    }
}

export class Elite extends Base {
    level: Phase = Phase.Up;

    static readonly inherited = StateMachine.of<Elite, Phase>(g => g.phase) // expect: PTS0004
        .state(Phase.Up, { simulate: g => g.climb() });

    override climb(): void { // expect: PTS0004
        this.count += 3;
    }

    @simulate
    push(): void {
        Base.fine.run(this); // expect: PTS0002
    }
}

export class Other extends Simulated {
    phase: Phase = Phase.Up;

    nothing(): void {
        this.phase = Phase.Up;
    }
}
