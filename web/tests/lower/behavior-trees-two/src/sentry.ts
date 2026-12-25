import { BehaviorStatus, BehaviorTree, Events, Simulated, on, simulate, type i32 } from "@purrnet/cheetah";

const REST = 3;

/** Two trees of one class, both run each tick: each goes on from where it was, whatever the other does. */
export class Sentry extends Simulated {
    steps: i32 = 0;
    shouts: i32 = 0;
    startled = false;

    static readonly legs = BehaviorTree.sequence<Sentry>(BehaviorTree.wait<Sentry>(REST), s => s.step());
    static readonly voice = BehaviorTree.selector<Sentry>(BehaviorTree.cooldown<Sentry>(5, s => s.shout()));

    @on(Events.Started)
    static start(): void {
        Sentry.spawn({});
    }

    @simulate
    think(): void {
        Sentry.legs.run(this);
        Sentry.voice.run(this);
        if (this.startled) {
            this.startled = false;
            Sentry.legs.reset(this);
        }
    }

    step(): BehaviorStatus {
        this.steps += 1;
        return BehaviorStatus.Success;
    }

    shout(): BehaviorStatus {
        this.shouts += 1;
        return BehaviorStatus.Success;
    }
}
