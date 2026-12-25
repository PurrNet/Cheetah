import { BehaviorStatus, BehaviorTree, Simulated, simulate, type i32 } from "@purrnet/cheetah";

export class Scout extends Simulated {
    steps: i32 = 0;
    friend: Scout | null = null;

    static readonly legs = BehaviorTree.selector<Scout>(s => s.step());
    static readonly given = BehaviorTree.selector<Scout>(s => s.go(2)); // expect: PTS0004

    @simulate
    think(): void {
        Scout.legs.run(this);
        if (this.friend !== null) {
            Scout.legs.reset(this.friend);
            Scout.legs.run(this.friend); // expect: PTS0002
        }
        const made = Scout.spawn({});
        Scout.legs.reset(made); // expect: PTS0002
    }

    go(by: i32): BehaviorStatus {
        this.steps += by;
        return BehaviorStatus.Success;
    }

    step(): BehaviorStatus {
        return this.go(1);
    }
}

export class Runner extends Scout {
    override step(): BehaviorStatus { // expect: PTS0004
        return this.go(3);
    }
}
