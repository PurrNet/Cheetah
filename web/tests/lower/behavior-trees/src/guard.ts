import { BehaviorStatus, BehaviorTree, Events, Simulated, on, simulate, type i32 } from "@purrnet/cheetah";

export class Guard extends Simulated {
    alert = false;
    attacks: i32 = 0;
    patrols: i32 = 0;
    partner: Guard | null = null;

    static readonly tree: BehaviorTree<Guard> = BehaviorTree.selector<Guard>(
        BehaviorTree.sequence<Guard>(g => g.see(), g => g.attack()),
        BehaviorTree.cooldown<Guard>(10, g => g.patrol()),
    );

    @on(Events.Started)
    static start(): void {
        Guard.spawn({});
    }

    @simulate
    tick(): void {
        Guard.tree.run(this);
        // The one it calls starts over too
        if (this.alert && this.partner !== null) Guard.tree.reset(this.partner);
    }

    see(): BehaviorStatus {
        return this.alert ? BehaviorStatus.Success : BehaviorStatus.Failure;
    }

    attack(): BehaviorStatus {
        this.attacks += 1;
        return BehaviorStatus.Success;
    }

    patrol(): BehaviorStatus {
        this.patrols += 1;
        return BehaviorStatus.Running;
    }
}
